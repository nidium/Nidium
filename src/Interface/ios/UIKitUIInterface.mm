/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "UIKitUIInterface.h"
#include "Interface/LoopTurn.h"

#import <CoreHaptics/CoreHaptics.h>
#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <objc/runtime.h>

#include <algorithm>
#include <mach/mach_time.h>

#include <ape_common.h>
#include <ape_events_loop.h>

#include "Binding/JSUtils.h"
#include "Core/Utils.h"
#include "Core/Messages.h"
#include "Frontend/Context.h"
#include "Frontend/NML.h"
#include "Graphics/MetalContext.h"
#include "Graphics/SkiaContext.h"
#include "include/core/SkGraphics.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#ifdef NIDIUM_GRAPHITE
#include "Graphics/GraphiteContext.h"
#endif
#include "NidiumTextInput.h"
#include "NidiumView.h"
#include "Interface/SystemInterface.h"

/* The file is built without ARC : what is kept is retained by hand */

using Nidium::Interface::UIKitUIInterface;

// {{{ The display link and the loop
@interface NidiumLinkTarget : NSObject
@property (nonatomic, assign) UIKitUIInterface *ui;
@end

@implementation NidiumLinkTarget
@synthesize ui;

- (void)refresh:(CADisplayLink *)link
{
    /*
        The time the frame drawn now is displayed at, in nanoseconds like
        Utils::GetTick() : both count the time of mach_absolute_time()
    */
    self.ui->displayRefreshed(static_cast<uint64_t>(link.targetTimestamp * 1e9));
}
@end

static void LoopReadable(CFFileDescriptorRef fd, CFOptionFlags flags, void *info)
{
    static_cast<UIKitUIInterface *>(info)->stepLoop();
}

static void LoopTimer(CFRunLoopTimerRef timer, void *info)
{
    static_cast<UIKitUIInterface *>(info)->stepLoop();
}
// }}}


namespace Nidium {
namespace Interface {

/* What UIKit calls : a turn, then the timers it made, which stepLoop() didn't see */
class UIKitTurn
{
public:
    UIKitTurn(UIKitUIInterface *ui, ape_global *ape) : m_After{ ui }, m_Turn(ape)
    {
    }

private:
    struct After
    {
        UIKitUIInterface *ui;
        ~After()
        {
            ui->armLoopTimer();
        }
    };

    /* In this order : the end of the turn makes timers too (V8) */
    After m_After;
    LoopTurn m_Turn;
};

UIKitUIInterface::UIKitUIInterface() : UIInterface()
{
    /* What a finger throws goes on as the system makes it go on (NidiumView) */
    m_TouchScroll.setSystemMomentum(true);
}

void UIKitUIInterface::stopSystemMomentum()
{
    [static_cast<NidiumView *>(m_View) stopMomentum];
}

/*
    The link is on the run loop of the thread of the loop : the frame runs from
    here, without the wake up of the loop that the display link of macOS needs
    (another thread). Not while a turn of the loop or a frame runs already (a
    run loop that runs inside one : an alert, what UIKit waits for).
*/
/*
    The display link stops once kIdleTicks of its ticks in a row drew nothing (80 ms
    at 120 Hz) : an application at rest doesn't wake the processor 120 times a second. What may need
    a frame wakes it up : an event of the system (queueEvent()), a turn of the loop where JS ran or a
    message was handled (stepLoop(), as Context::needsFrame() counts them), the keyboard that moves.
*/
void UIKitUIInterface::displayRefreshed(uint64_t time)
{
    UIKitTurn turn(this, m_Gnet);

    if (m_Busy) {
        return;
    }

    NidiumView *view = static_cast<NidiumView *>(m_View);

    m_Busy = true;
    /* Its size first : given to the application before this frame */
    [view keyboardStep];
    /* Where the field typed in is now (the page scrolled) */
    [static_cast<NidiumTextInput *>(m_TextInput) follow];
    this->displayRefresh(time);
    m_Busy = false;

    if (m_TickRanFrame || !m_Events.empty() || m_TouchScroll.busy() || view.keyboardMoves || m_TextPending > 0) {
        m_IdleTicks = 0;
    } else if (++m_IdleTicks >= kIdleTicks && m_DisplayLink) {
        /* At rest */
        static_cast<CADisplayLink *>(m_DisplayLink).paused = YES;
        m_DisplayIdle = true;
    }
}

UIKitUIInterface::~UIKitUIInterface()
{
    this->stopDisplayLink();
    this->stopTextInput();
    this->setView(nullptr);

    for (void *generator : m_Impacts) {
        [static_cast<id>(generator) release];
    }

    [static_cast<id>(m_Notifications) release];
    [static_cast<id>(m_Selection) release];
    [static_cast<CHHapticEngine *>(m_HapticEngine) stop];
    [static_cast<id>(m_HapticEngine) release];
}

void UIKitUIInterface::setView(void *view)
{
    UIKitTurn turn(this, m_Gnet);

    NidiumView *old = static_cast<NidiumView *>(m_View);

    if (old == view) {
        return;
    }

    old.ui = nullptr;
    [old release];

    m_View = [static_cast<NidiumView *>(view) retain];

    if (!view) {
        return;
    }

    NidiumView *next = static_cast<NidiumView *>(view);

    next.ui = this;

    if (m_TextInput) {
        /* The field is typed in from the new view */
        NidiumTextInput *field = static_cast<NidiumTextInput *>(m_TextInput);

        [next addSubview:field];
        [field becomeFirstResponder];
    }

    /* A scene connected again : what is drawn goes in the new view, which may have another size */
    if (m_Initialized && m_Renderer) {
        static_cast<Graphics::MetalContext *>(m_Renderer)->setHost(next.layer, nullptr);
        [next tellSize];
        [next safeAreaInsetsDidChange];
    }
}

unsigned long UIKitUIInterface::s_Orientations = UIInterfaceOrientationMaskAllButUpsideDown;

/*
    What the NML asks of the window : the only way it turns (<orientation>), and the size it needs at
    least (<minsize>), down to which it's scaled on a smaller screen (NidiumContainer). The pixels of
    the canvases are then the ones of the screen : the ratio is the one of the screen, scaled too, for
    the size the screen has in the orientation of the application.
*/
void UIKitUIInterface::fitApplication()
{
    NidiumView *view           = static_cast<NidiumView *>(m_View);
    NidiumContainer *container = [view.superview isKindOfClass:[NidiumContainer class]]
                                     ? static_cast<NidiumContainer *>(view.superview)
                                     : nil;

    if (!container || !m_Nml) {
        return;
    }

    const Frontend::NML::Orientation orientation = m_Nml->getMetaOrientation();

    s_Orientations = orientation == Frontend::NML::kOrientation_Landscape  ? UIInterfaceOrientationMaskLandscape
                     : orientation == Frontend::NML::kOrientation_Portrait ? UIInterfaceOrientationMaskPortrait
                                                                           : UIInterfaceOrientationMaskAllButUpsideDown;

    UIWindow *window = view.window;
    CGSize size      = container.bounds.size;
    bool tall        = size.height > size.width;

    if (window && orientation != Frontend::NML::kOrientation_Any) {
        UIWindowSceneGeometryPreferencesIOS *preferences =
            [[UIWindowSceneGeometryPreferencesIOS alloc] initWithInterfaceOrientations:static_cast<UIInterfaceOrientationMask>(s_Orientations)];

        [window.rootViewController setNeedsUpdateOfSupportedInterfaceOrientations];
        [window.windowScene requestGeometryUpdateWithPreferences:preferences errorHandler:nil];
        [preferences release];

        /* It turns later : what the size will be */
        if ((orientation == Frontend::NML::kOrientation_Landscape) == tall) {
            size = CGSizeMake(size.height, size.width);
        }
    }

    container.fitSize = CGSizeMake(m_Nml->getMetaMinWidth(), m_Nml->getMetaMinHeight());
    [container layoutIfNeeded];

    CGFloat screen = window ? window.traitCollection.displayScale : 2;
    CGFloat scale  = [container scaleFor:size];

    /*
        The ratio is decided once (nothing follows a change of it yet) : an application that turns has the
        larger of the scales of the two orientations, so that it's sharp in both (the other one draws a
        few more pixels than the screen shows)
    */
    if (orientation == Frontend::NML::kOrientation_Any) {
        scale = MAX(scale, [container scaleFor:CGSizeMake(size.height, size.width)]);
    }

    SystemInterface::GetInstance()->setBackingStorePixelRatio(
        static_cast<float>(screen * scale));
}

bool UIKitUIInterface::createWindow(int width, int height)
{
    NidiumView *view = static_cast<NidiumView *>(m_View);

    if (!view) {
        ndm_log(NDM_LOG_ERROR, "UIInterface", "No view to draw in");
        return false;
    }

    if (!m_Initialized) {
        this->fitApplication();

        /* The size the application asks for is the one of the view : the screen, or what the system gives */
        m_Width  = static_cast<int>(view.bounds.size.width);
        m_Height = static_cast<int>(view.bounds.size.height);

        if ((m_Renderer = Graphics::MetalContext::Create(view.layer, nullptr)) == nullptr) {
            return false;
        }

        UIEdgeInsets insets = view.safeAreaInsets;

        this->setSafeArea(insets.top, insets.right, insets.bottom, insets.left);
        this->setColorScheme(view.traitCollection.userInterfaceStyle == UIUserInterfaceStyleDark);

        this->initControls();
        this->onWindowCreated();

        m_Initialized = true;
    }

    /* This will create root canvas, initial size and so on */
    m_NidiumCtx->setUIObject(this);

    return true;
}

void UIKitUIInterface::runLoop()
{
    ape_global *ape = m_Gnet;

    /* What the loop of nidium waits for (sockets, wake ups...) : a source of the run loop */
    CFFileDescriptorContext context = { 0, this, nullptr, nullptr, nullptr };
    CFFileDescriptorRef fd = CFFileDescriptorCreate(kCFAllocatorDefault, APE_loop_fd(ape), false, LoopReadable, &context);
    CFRunLoopSourceRef source = CFFileDescriptorCreateRunLoopSource(kCFAllocatorDefault, fd, 0);

    CFRunLoopAddSource(CFRunLoopGetMain(), source, kCFRunLoopCommonModes);
    CFFileDescriptorEnableCallBacks(fd, kCFFileDescriptorReadCallBack);

    /* Its timers : a timer of the run loop, set at each turn for the next one */
    CFRunLoopTimerContext timerContext = { 0, this, nullptr, nullptr, nullptr };
    CFRunLoopTimerRef timer = CFRunLoopTimerCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent(),
                                                   1e9, 0, 0, LoopTimer, &timerContext);

    CFRunLoopAddTimer(CFRunLoopGetMain(), timer, kCFRunLoopCommonModes);

    m_LoopFD     = fd;
    m_LoopSource = source;
    m_LoopTimer  = timer;

    /* If the display link stops (it shouldn't while the application is active), frames still run */
    APE_timer_create(m_Gnet, 1, UIInterface::HandleEvents, static_cast<void *>(this));

    this->startDisplayLink();
    this->stepLoop();
}

void UIKitUIInterface::stepLoop()
{
    /* A run loop that runs inside a turn (an alert) : the loop goes on once it's over */
    if (m_Busy) {
        return;
    }

    uint64_t entries  = Binding::JSAutoEntry::Count();
    uint64_t messages = Core::Messages::HandledCount();

    m_Busy       = true;
    int64_t next = APE_loop_step(m_Gnet, 0);
    m_Busy       = false;

    if (Binding::JSAutoEntry::Count() != entries || Core::Messages::HandledCount() != messages) {
        /* What ran may have changed what is displayed */
        this->wakeDisplay();
    }

    /* The callbacks of a CFFileDescriptor are given once : asked again */
    if (m_LoopFD) {
        CFFileDescriptorEnableCallBacks(static_cast<CFFileDescriptorRef>(m_LoopFD), kCFFileDescriptorReadCallBack);
    }

    if (m_LoopTimer) {
        CFRunLoopTimerSetNextFireDate(static_cast<CFRunLoopTimerRef>(m_LoopTimer),
                                      CFAbsoluteTimeGetCurrent() + static_cast<double>(next) / 1e9);
    }
}

void UIKitUIInterface::armLoopTimer()
{
    /* stepLoop() sets it when it ends */
    if (!m_LoopTimer || m_Busy) {
        return;
    }

    CFRunLoopTimerRef timer = static_cast<CFRunLoopTimerRef>(m_LoopTimer);
    CFAbsoluteTime next     = CFAbsoluteTimeGetCurrent() + static_cast<double>(ape_timers_next_ns(m_Gnet)) / 1e9;

    if (next < CFRunLoopTimerGetNextFireDate(timer)) {
        CFRunLoopTimerSetNextFireDate(timer, next);
    }
}

void UIKitUIInterface::startDisplayLink()
{
    if (m_DisplayLink || m_Suspended || getenv("NIDIUM_NO_DISPLAY_LINK") != nullptr) {
        return;
    }

    NidiumLinkTarget *target = [[NidiumLinkTarget alloc] init];
    target.ui                = this;

    CADisplayLink *link = [CADisplayLink displayLinkWithTarget:target selector:@selector(refresh:)];

    /* Up to the refresh rate of the screen (120 Hz with ProMotion : CADisableMinimumFrameDurationOnPhone) */
    link.preferredFrameRateRange = CAFrameRateRangeMake(30, 120, 120);
    [link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];

    m_DisplayLink = [link retain];
    m_LinkTarget  = target;

    this->startDisplayPacing();
}

void UIKitUIInterface::stopDisplayLink()
{
    m_DisplayIdle = false;
    m_IdleTicks   = 0;

    if (!m_DisplayLink) {
        return;
    }

    CADisplayLink *link = static_cast<CADisplayLink *>(m_DisplayLink);

    [link invalidate];
    [link release];
    [static_cast<NidiumLinkTarget *>(m_LinkTarget) release];

    m_DisplayLink = nullptr;
    m_LinkTarget  = nullptr;

    this->stopDisplayPacing();
}

void UIKitUIInterface::setActive(bool active)
{
    UIKitTurn turn(this, m_Gnet);

    if (m_Suspended == !active) {
        return;
    }

    m_Suspended = !active;

    if (active) {
        this->startDisplayLink();

        /* What was shown may be gone */
        this->queueEvent([this] { this->windowExposed(); });
    } else {
        this->stopDisplayLink();
    }
}

void UIKitUIInterface::setSystemBars(const SystemBars &bars)
{
    UIInterface::setSystemBars(bars);

    UIViewController *controller = static_cast<NidiumView *>(m_View).window.rootViewController;

    if (!controller) {
        /* Asked before the window is there : its controller reads them when it shows */
        return;
    }

    [UIView animateWithDuration:0.25 animations:^{
        [controller setNeedsStatusBarAppearanceUpdate];
    }];
    [controller setNeedsUpdateOfHomeIndicatorAutoHidden];
    [controller setNeedsUpdateOfScreenEdgesDeferringSystemGestures];
}

/* A message over the view, in the style of the system (its colors, dark or light, and its font) */
void UIKitUIInterface::applicationFailed(const char *reason)
{
    NidiumView *view = static_cast<NidiumView *>(m_View);
    UIView *host     = view.superview ?: view;

    ndm_logf(NDM_LOG_ERROR, "nidium", "The application can't be run : %s", reason ? reason : "unknown error");

    if (!host) {
        return;
    }

    UILabel *label = [[UILabel alloc] initWithFrame:CGRectInset(host.bounds, 32, 0)];

    label.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    label.numberOfLines    = 0;
    label.textAlignment    = NSTextAlignmentCenter;
    label.font             = [UIFont preferredFontForTextStyle:UIFontTextStyleBody];
    label.textColor        = [UIColor secondaryLabelColor];
    NSString *why = reason ? @(reason) : @"unknown error";

    /* (The reason is a part of a sentence elsewhere : its own here) */
    why        = [[[why substringToIndex:MIN(why.length, 1)] uppercaseString] stringByAppendingString:why.length > 0 ? [why substringFromIndex:1] : @""];
    label.text = [NSString stringWithFormat:@"This application can't be opened.\n\n%@.", why];

    UIView *screen = [[UIView alloc] initWithFrame:host.bounds];

    screen.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    screen.backgroundColor  = [UIColor systemBackgroundColor];
    [screen addSubview:label];
    [host addSubview:screen];
    [label release];
    [screen release];
}

// {{{ Haptics
/* What the system has : the generators of UIKit, made once and kept (prepared, the next one is on time) */
bool UIKitUIInterface::haptic(Haptic kind, float intensity)
{
    switch (kind) {
        case kHaptic_Success:
        case kHaptic_Warning:
        case kHaptic_Error: {
            if (!m_Notifications) {
                m_Notifications = [[UINotificationFeedbackGenerator alloc] init];
            }

            UINotificationFeedbackGenerator *generator = static_cast<UINotificationFeedbackGenerator *>(m_Notifications);

            [generator notificationOccurred:kind == kHaptic_Success   ? UINotificationFeedbackTypeSuccess
                                            : kind == kHaptic_Warning ? UINotificationFeedbackTypeWarning
                                                                      : UINotificationFeedbackTypeError];
            [generator prepare];

            return true;
        }
        case kHaptic_Selection: {
            if (!m_Selection) {
                m_Selection = [[UISelectionFeedbackGenerator alloc] init];
            }

            UISelectionFeedbackGenerator *generator = static_cast<UISelectionFeedbackGenerator *>(m_Selection);

            [generator selectionChanged];
            [generator prepare];

            return true;
        }
        default: {
            static const UIImpactFeedbackStyle styles[] = { UIImpactFeedbackStyleLight, UIImpactFeedbackStyleMedium,
                                                            UIImpactFeedbackStyleHeavy, UIImpactFeedbackStyleSoft,
                                                            UIImpactFeedbackStyleRigid };
            const int index = static_cast<int>(kind);

            if (index < 0 || index >= 5) {
                return false;
            }

            if (!m_Impacts[index]) {
                m_Impacts[index] = [[UIImpactFeedbackGenerator alloc] initWithStyle:styles[index]];
            }

            UIImpactFeedbackGenerator *generator = static_cast<UIImpactFeedbackGenerator *>(m_Impacts[index]);

            [generator impactOccurredWithIntensity:intensity];
            [generator prepare];

            return true;
        }
    }
}

/*
    A pattern : Core Haptics, whose engine is made the first time and started again when the system stopped
    it (the application went in the background, the audio session was reset)
*/
bool UIKitUIInterface::hapticPattern(const std::vector<HapticEvent> &events)
{
    if (![CHHapticEngine capabilitiesForHardware].supportsHaptics) {
        return false;
    }

    NSError *error = nil;

    if (!m_HapticEngine) {
        CHHapticEngine *engine = [[CHHapticEngine alloc] initAndReturnError:&error];

        if (!engine) {
            ndm_logf(NDM_LOG_ERROR, "Haptics", "No engine (%s)", error.localizedDescription.UTF8String);
            return false;
        }

        /* What the system ends, the next pattern starts again */
        engine.playsHapticsOnly = YES;
        engine.resetHandler     = ^{
          [engine startAndReturnError:nil];
        };
        m_HapticEngine = engine;
    }

    CHHapticEngine *engine = static_cast<CHHapticEngine *>(m_HapticEngine);
    NSMutableArray<CHHapticEvent *> *list = [NSMutableArray arrayWithCapacity:events.size()];

    for (const HapticEvent &one : events) {
        NSArray<CHHapticEventParameter *> *parameters = @[
            [[[CHHapticEventParameter alloc] initWithParameterID:CHHapticEventParameterIDHapticIntensity
                                                           value:one.intensity] autorelease],
            [[[CHHapticEventParameter alloc] initWithParameterID:CHHapticEventParameterIDHapticSharpness
                                                           value:one.sharpness] autorelease]
        ];
        CHHapticEvent *event = one.duration > 0
            ? [[CHHapticEvent alloc] initWithEventType:CHHapticEventTypeHapticContinuous
                                            parameters:parameters
                                          relativeTime:one.time
                                              duration:one.duration]
            : [[CHHapticEvent alloc] initWithEventType:CHHapticEventTypeHapticTransient
                                            parameters:parameters
                                          relativeTime:one.time];

        [list addObject:event];
        [event release];
    }

    CHHapticPattern *pattern = [[[CHHapticPattern alloc] initWithEvents:list parameters:@[] error:&error] autorelease];
    id<CHHapticPatternPlayer> player = pattern ? [engine createPlayerWithPattern:pattern error:&error] : nil;

    if (!player || ![engine startAndReturnError:&error] || ![player startAtTime:CHHapticTimeImmediate error:&error]) {
        ndm_logf(NDM_LOG_ERROR, "Haptics", "The pattern isn't played (%s)",
                 error ? error.localizedDescription.UTF8String : "?");
        return false;
    }

    return true;
}
// }}}

void UIKitUIInterface::memoryWarning()
{
    UIKitTurn turn(this, m_Gnet);

    if (m_NidiumCtx && m_NidiumCtx->getNJS()) {
        m_NidiumCtx->getNJS()->gc();
    }

    /* What Skia keeps to draw faster : textures, glyphs */
    if (SkiaGPU *gr = Graphics::SkiaContext::GetGrContext()) {
        gr->freeGpuResources();
    }

    SkGraphics::PurgeFontCache();
}

void UIKitUIInterface::queueEvent(std::function<void()> event)
{
    m_Events.push_back(std::move(event));
    this->wakeDisplay();
}


void UIKitUIInterface::wakeDisplay()
{
    m_IdleTicks = 0;

    if (!m_DisplayIdle) {
        return;
    }

    m_DisplayIdle = false;

    if (m_DisplayLink) {
        static_cast<CADisplayLink *>(m_DisplayLink).paused = NO;
    }
}

bool UIKitUIInterface::pollEvents()
{
    if (m_Events.empty()) {
        return false;
    }

    std::vector<std::function<void()>> events;

    events.swap(m_Events);

    for (auto &event : events) {
        event();
    }

    return true;
}

void UIKitUIInterface::viewResized(int width, int height)
{
    UIKitTurn turn(this, m_Gnet);

    if (!m_Initialized) {
        return;
    }

    this->queueEvent([this, width, height] { this->windowResized(width, height); });
}

// {{{ Text input
void UIKitUIInterface::startTextInput(const TextInputOptions &options)
{
    NidiumView *view = static_cast<NidiumView *>(m_View);

    if (!view) {
        return;
    }

    NidiumTextInput *field = static_cast<NidiumTextInput *>(m_TextInput);

    if (!field) {
        field       = [[NidiumTextInput alloc] initWithFrame:CGRectMake(0, 0, 1, 1)];
        m_TextInput = field;
    }

    if (field.superview != view) {
        [view addSubview:field];
    }

    /* The application gives the field next (setTextInputState()) */
    [field clear];
    [field setOptions:options];

    if (!field.isFirstResponder) {
        [field becomeFirstResponder];
    }
}

void UIKitUIInterface::stopTextInput()
{
    NidiumTextInput *field = static_cast<NidiumTextInput *>(m_TextInput);

    if (!field) {
        return;
    }

    m_TextInput = nullptr;

    if (field.isFirstResponder) {
        /* The view gets the keys of a keyboard again, the one of the screen goes */
        NidiumView *view = static_cast<NidiumView *>(m_View);

        if (!view || ![view becomeFirstResponder]) {
            [field resignFirstResponder];
        }
    }

    [field removeFromSuperview];
    [field release];
}

void UIKitUIInterface::setTextInputArea(int x, int y, int width, int height)
{
    if (m_TextInput) {
        [static_cast<NidiumTextInput *>(m_TextInput) setCaret:CGRectMake(x, y, width, height)];
    }
}

bool UIKitUIInterface::setTextInputLayout(uint64_t canvas,
                                          std::shared_ptr<Graphics::Paragraph> paragraph,
                                          float x,
                                          float y,
                                          int64_t caretColor)
{
    NidiumTextInput *field = static_cast<NidiumTextInput *>(m_TextInput);

    if (!field) {
        return false;
    }

    const bool known = canvas != 0 && paragraph != nullptr;

    [field setLayoutCanvas:known ? canvas : 0 paragraph:std::move(paragraph) x:x y:y];

    /* The caret, the selection and its handles of UITextInteraction have the tint of the view : caret-color */
    UIColor *tint = nil;

    if (caretColor >= 0) {
        const uint32_t rgba = static_cast<uint32_t>(caretColor);

        tint = [UIColor colorWithRed:((rgba >> 24) & 0xff) / 255.0
                               green:((rgba >> 16) & 0xff) / 255.0
                                blue:((rgba >> 8) & 0xff) / 255.0
                               alpha:(rgba & 0xff) / 255.0];
    }

    if (tint != field.tintColor && ![tint isEqual:field.tintColor]) {
        field.tintColor = tint;
    }

    /* UITextInteraction draws the caret and the selection */
    return known;
}

void UIKitUIInterface::setTextInputState(const char *text, int start, int end)
{
    if (!m_TextInput || !text || m_TextPending > 0) {
        return;
    }

    NSString *value = [NSString stringWithUTF8String:text] ?: @"";

    start = std::max(start, 0);
    end   = std::max(end, start);

    [static_cast<NidiumTextInput *>(m_TextInput) setText:value selection:NSMakeRange(start, end - start)];
}
// }}}

void UIKitUIInterface::quitApplication()
{
    /* An application of iOS isn't supposed to end itself : only for what asks for it (tests) */
    Core::Utils::Exit(0);
}

// {{{ The file dialogs
/*
    What the picker of the system answers to. -delegate is weak and the file is built without
    ARC, so the picker keeps it as an associated object and it goes when the picker does, after
    every call it could make -- releasing itself from the answer would leave the picker pointing
    at it. |m_Done| is called exactly once : a sheet that is swiped away calls no delegate of the
    picker, only the one of its presentation.
*/
@interface NidiumDocumentPicker
    : NSObject <UIDocumentPickerDelegate, UIAdaptivePresentationControllerDelegate>
{
@public
    std::function<void(const std::vector<std::string> &paths)> m_Done;
    /* Where to save : the name the file gets in the directory that is picked. Empty to open */
    std::string m_Name;
    /* The URLs are not copies : they can only be read while their scope is held */
    bool m_Scoped;
}
@end

@implementation NidiumDocumentPicker

- (void)answer:(const std::vector<std::string> &)paths
{
    if (!m_Done) {
        return;
    }

    std::function<void(const std::vector<std::string> &paths)> done;

    /* Once : the delegate of the presentation can be called after the one of the picker */
    std::swap(done, m_Done);
    done(paths);
}

- (void)documentPicker:(UIDocumentPickerViewController *)controller
    didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls
{
    std::vector<std::string> paths;

    for (NSURL *url in urls) {
        /*
            Nothing stops holding it : the application is given a path and reads or writes it
            whenever it likes, which is what the other platforms promise. A copy
            (UIDocumentPickerModeImport) needs none of this -- the file is the application's own.
        */
        if (m_Scoped) {
            [url startAccessingSecurityScopedResource];
        }

        const char *path = [[url path] UTF8String];

        if (!path) {
            continue;
        }

        paths.push_back(m_Name.empty() ? std::string(path)
                                       : std::string(path) + "/" + m_Name);
    }

    [self answer:paths];
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller
{
    [self answer:std::vector<std::string>()];
}

- (void)presentationControllerDidDismiss:(UIPresentationController *)controller
{
    [self answer:std::vector<std::string>()];
}

@end

/*
    Content types of UTType since iOS 14, strings of UTI before it : an extension can only be
    turned into a type with UniformTypeIdentifiers, so an older system is offered every file
    rather than the ones that were asked for.
*/
/* The key the picker keeps its delegate under */
static char kNidiumPickerDelegate;

static UIDocumentPickerViewController *MakePicker(const std::vector<std::string> &types,
                                                  bool directories,
                                                  bool copies)
{
    if (@available(iOS 14.0, *)) {
        NSMutableArray<UTType *> *wanted = [NSMutableArray arrayWithCapacity:types.size() + 1];

        if (directories) {
            [wanted addObject:UTTypeFolder];
        } else {
            for (const std::string &type : types) {
                UTType *one = [UTType typeWithFilenameExtension:@(type.c_str())];

                if (one) {
                    [wanted addObject:one];
                }
            }
            /* Nothing to filter on asks for every file, as it does on the other platforms */
            if (wanted.count == 0) {
                [wanted addObject:UTTypeItem];
            }
        }

        return [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:wanted
                                                                          asCopy:copies ? YES : NO];
    }

    return [[UIDocumentPickerViewController alloc]
        initWithDocumentTypes:@[ directories ? @"public.folder" : @"public.item" ]
                       inMode:copies ? UIDocumentPickerModeImport
                                     : UIDocumentPickerModeOpen];
}

void UIKitUIInterface::pickDocuments(const std::vector<std::string> &types,
                                     bool directories,
                                     bool multiple,
                                     const std::string &name,
                                     std::function<void(const std::vector<std::string> &paths)> done)
{
    NidiumView *view             = static_cast<NidiumView *>(m_View);
    UIViewController *controller = view ? view.window.rootViewController : nil;

    if (!controller) {
        /* No window of the system yet : nobody is there to answer */
        done({});
        return;
    }

    /*
        A file is copied into the application, which is then its own and needs no scope to be
        read; a directory can't be, so it is taken as it is
    */
    const bool copies                      = !directories;
    UIDocumentPickerViewController *picker = MakePicker(types, directories, copies);
    NidiumDocumentPicker *delegate         = [[NidiumDocumentPicker alloc] init];

    delegate->m_Done   = done;
    delegate->m_Name   = name;
    delegate->m_Scoped = !copies;

    picker.delegate                = delegate;
    picker.allowsMultipleSelection = multiple ? YES : NO;

    /* The picker owns it : it is released when the picker is, after any call it could make */
    objc_setAssociatedObject(picker, &kNidiumPickerDelegate, delegate,
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [delegate release];

    [controller presentViewController:picker animated:YES completion:nil];

    /* Once it is presented : the controller of the presentation is the one of the style it got */
    picker.presentationController.delegate = delegate;

    /* The controller of the view keeps it now */
    [picker release];
}

void UIKitUIInterface::openFileDialog(const OpenFileOptions &options,
                                      std::function<void(const std::vector<std::string> &paths)> done)
{
    this->pickDocuments(options.types, options.directories, options.multiple, "", done);
}

void UIKitUIInterface::saveFileDialog(const SaveFileOptions &options,
                                      std::function<void(const char *path)> done)
{
    /*
        iOS has no panel that asks where to save : the picker asks for the directory and the
        name of the file goes in it. The file isn't made, as on the other platforms, and
        nothing asks about one that is already there -- a picker of a directory doesn't list
        what is in it, so there is nothing to ask about before the application writes.
    */
    const std::string name = UIInterface::WithExtension(
        options.name.empty() ? std::string("Untitled") : options.name, options.types);

    this->pickDocuments(options.types, true, false, name,
                        [done](const std::vector<std::string> &paths) {
                            done(paths.empty() ? nullptr : paths[0].c_str());
                        });
}
// }}}

void UIKitUIInterface::getScreenSize(int *width, int *height)
{
    NidiumView *view = static_cast<NidiumView *>(m_View);
    CGSize size      = view && view.window ? view.window.bounds.size : CGSizeMake(m_Width, m_Height);

    if (width) *width = static_cast<int>(size.width);
    if (height) *height = static_cast<int>(size.height);
}

void UIKitUIInterface::setClipboardText(const char *text)
{
    [UIPasteboard generalPasteboard].string = @(text ? text : "");
}

char *UIKitUIInterface::getClipboardText()
{
    if (m_HasPasted) {
        m_HasPasted = false;

        return strdup(m_Pasted.c_str());
    }

    /* Reading it shows the system's banner (or asks) : it's done on a paste the user asked for */
    NSString *text = [UIPasteboard generalPasteboard].string;

    return text ? strdup(text.UTF8String) : nullptr;
}

} // namespace Interface
} // namespace Nidium
