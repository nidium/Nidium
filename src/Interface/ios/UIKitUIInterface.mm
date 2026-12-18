/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "UIKitUIInterface.h"

#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>

#include <algorithm>
#include <mach/mach_time.h>

#include <ape_events_loop.h>

#include "Core/Utils.h"
#include "Frontend/Context.h"
#include "Graphics/MetalContext.h"
#include "Graphics/SkiaContext.h"
#include "include/core/SkGraphics.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "NidiumTextInput.h"
#include "NidiumView.h"
#include "System.h"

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
void UIKitUIInterface::displayRefreshed(uint64_t time)
{
    if (m_Busy) {
        return;
    }

    m_Busy = true;
    /* Its size first : given to the application before this frame */
    [static_cast<NidiumView *>(m_View) keyboardStep];
    /* Where the field typed in is now (the page scrolled) */
    [static_cast<NidiumTextInput *>(m_TextInput) follow];
    this->displayRefresh(time);
    m_Busy = false;
}

UIKitUIInterface::~UIKitUIInterface()
{
    this->stopDisplayLink();
    this->stopTextInput();
    this->setView(nullptr);
}

void UIKitUIInterface::setView(void *view)
{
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

bool UIKitUIInterface::createWindow(int width, int height)
{
    NidiumView *view = static_cast<NidiumView *>(m_View);

    if (!view) {
        ndm_log(NDM_LOG_ERROR, "UIInterface", "No view to draw in");
        return false;
    }

    if (!m_Initialized) {
        /* The size the application asks for is the one of the view : the screen, or what the system gives */
        m_Width  = static_cast<int>(view.bounds.size.width);
        m_Height = static_cast<int>(view.bounds.size.height);

        if ((m_Renderer = Graphics::MetalContext::Create(view.layer, nullptr)) == nullptr) {
            return false;
        }

        UIEdgeInsets insets = view.safeAreaInsets;

        this->setSafeArea(insets.top, insets.right, insets.bottom, insets.left);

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

    m_Busy       = true;
    int64_t next = APE_loop_step(m_Gnet, 0);
    m_Busy       = false;

    /* The callbacks of a CFFileDescriptor are given once : asked again */
    if (m_LoopFD) {
        CFFileDescriptorEnableCallBacks(static_cast<CFFileDescriptorRef>(m_LoopFD), kCFFileDescriptorReadCallBack);
    }

    if (m_LoopTimer) {
        CFRunLoopTimerSetNextFireDate(static_cast<CFRunLoopTimerRef>(m_LoopTimer),
                                      CFAbsoluteTimeGetCurrent() + static_cast<double>(next) / 1e9);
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

void UIKitUIInterface::memoryWarning()
{
    if (m_NidiumCtx && m_NidiumCtx->getNJS()) {
        m_NidiumCtx->getNJS()->gc();
    }

    /* What Skia keeps to draw faster : textures, glyphs */
    if (GrDirectContext *gr = Graphics::SkiaContext::GetGrContext()) {
        gr->freeGpuResources();
    }

    SkGraphics::PurgeFontCache();
}

void UIKitUIInterface::queueEvent(std::function<void()> event)
{
    m_Events.push_back(std::move(event));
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
                                          float y)
{
    NidiumTextInput *field = static_cast<NidiumTextInput *>(m_TextInput);

    if (!field) {
        return false;
    }

    const bool known = canvas != 0 && paragraph != nullptr;

    [field setLayoutCanvas:known ? canvas : 0 paragraph:std::move(paragraph) x:x y:y];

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

void UIKitUIInterface::openFileDialog(const char *files[],
                                      void (*cb)(void *nof, const char *lst[], uint32_t len),
                                      void *arg,
                                      int flags)
{
    /* TODO: UIDocumentPickerViewController */
    cb(arg, NULL, 0);
}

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
