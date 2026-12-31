/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#import "CocoaUIInterface.h"
#include "Interface/LoopTurn.h"

#import <sys/stat.h>
#import <objc/message.h>
#import <objc/runtime.h>

#import <Cocoa/Cocoa.h>
#import <CoreVideo/CoreVideo.h>
#import <mach/mach_time.h>
#import <AudioToolbox/AudioWorkInterval.h>
#import <os/clock.h>

#import <ape_netlib.h>

#import "CocoaUIInterface.h"
#import <SDL3/SDL.h>
#import "Graphics/GLHeader.h"
#import <Cocoa/Cocoa.h>
#import <sys/stat.h>

#import <Core/Messages.h>
#import <Core/Path.h>
#import "Frontend/InputHandler.h"
#import <Binding/JSNode.h>
#import <Binding/NidiumJS.h>

#import <Frontend/Context.h>
#import <Frontend/NML.h>
#import <Frontend/App.h>
#import <Binding/JSWindow.h>

#import "System.h"
#import "UIConsole.h"
#import "DragNSView.h"

/* What APE_loop_stop() clears (ape_netlib.c) */

#define NIDIUM_TITLEBAR_HEIGHT 0
#define NIDIUM_VSYNC 1

static const char *drawRect_Associated_obj = "_UIInterface";

@interface UICocoaInterfaceWrapper: NSObject {
    Nidium::Interface::UICocoaInterface *base;
}

- (NSMenu *) renderSystemTray;
- (void) menuClicked:(id)ev;
- (id) initWithUI:(Nidium::Interface::UICocoaInterface *)ui;

@end

@interface NSPointer : NSObject
{
@public
    void *m_Ptr;
}

- (id) initWithPtr:(void *)ptr;
@end

@implementation NSPointer
- (id) initWithPtr:(void *)ptr
{
    self = [super init];
    if (!self) return nil;

    self->m_Ptr = ptr;

    return self;
}
@end
@interface NidiumDrawRectResponder : NSView
    - (void) drawRect:(NSRect)dirtyRect;
@end

@implementation NidiumDrawRectResponder
- (void) drawRect:(NSRect)dirtyRect
{
    NSPointer *idthis = objc_getAssociatedObject(self, drawRect_Associated_obj);
    Nidium::Interface::UICocoaInterface *UI = (Nidium::Interface::UICocoaInterface *)idthis->m_Ptr;
    Nidium::Frontend::Context *ctx = UI->getNidiumContext();

    if (ctx && ctx->isSizeDirty()) {
#ifndef NIDIUM_WINDOW_RENDERER
        [(NSOpenGLContext *)UI->getGLContext() update];
#endif
        ctx->sizeChanged(UI->getWidth(), UI->getHeight());
    }
}
@end

@implementation UICocoaInterfaceWrapper

- (id) initWithUI:(Nidium::Interface::UICocoaInterface *)ui
{
    if (self = [super init]) {
        self->base = ui;
    }
    return self;
}

- (void) menuClicked:(id)sender
{
    NSString *identifier = [sender representedObject];

    Nidium::Binding::JSWindow *window = Nidium::Binding::JSWindow::GetObject(self->base->m_NidiumCtx->getNJS());
    if (window) {
        window->systemMenuClicked([identifier cStringUsingEncoding:NSUTF8StringEncoding]);
    }
}

- (NSMenu *) renderSystemTray
{
    Nidium::Interface::UICocoaInterface *ui = self->base;
    Nidium::Interface::SystemMenu &m_SystemMenu = ui->getSystemMenu();

    Nidium::Interface::SystemMenuItem *item = m_SystemMenu.items();
    if (!item) {
        return nil;
    }

    NSMenu *stackMenu = [[[NSMenu alloc] initWithTitle:@""] retain];

    while (item) {
        NSString *title = [NSString stringWithCString:item->title() encoding:NSUTF8StringEncoding];
        NSString *identifier = [NSString stringWithCString:item->id() encoding:NSUTF8StringEncoding];
        NSMenuItem *curMenu;
        if ([title isEqualToString:@"-"]) {
            curMenu = [NSMenuItem separatorItem];
        } else {
            curMenu =
                [[[NSMenuItem alloc] initWithTitle:title action:@selector(menuClicked:) keyEquivalent:@""] autorelease];
        }
        [stackMenu addItem:curMenu];
        [curMenu setEnabled:YES];

        item = item->m_Next;
        curMenu.target = self;

        [curMenu setRepresentedObject:identifier];
    }

    return stackMenu;
}

@end


namespace Nidium {
namespace Interface {

uint64_t ttfps = 0;

static __inline__ void ConvertNSRect(NSRect *r)
{
    r->origin.y = CGDisplayPixelsHigh(kCGDirectMainDisplay) - r->origin.y - r->size.height;
}

static NSWindow *NidiumCocoaWindow(SDL_Window *win)
{
    return (NSWindow *)SDL_GetPointerProperty(
        SDL_GetWindowProperties(win), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
        NULL);
}

void UICocoaInterface::quitApplication()
{
    this->stopDisplayLink();
    [[NSApplication sharedApplication] terminate:nil];
}

/*
    CVDisplayLink is deprecated since macOS 15, for a display link that needs
    macOS 14 and the run loop of the main thread, which nidium doesn't run.
*/
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

/* Called on the thread of the display link */
static CVReturn Nidium_displayLinkCallback(CVDisplayLinkRef link,
                                           const CVTimeStamp *now,
                                           const CVTimeStamp *outputTime,
                                           CVOptionFlags flagsIn,
                                           CVOptionFlags *flagsOut,
                                           void *arg)
{
    static const mach_timebase_info_data_t timebase = [] {
        mach_timebase_info_data_t info;
        mach_timebase_info(&info);
        return info;
    }();

    /*
        The time the frame drawn now will be displayed at, in nanoseconds
        like Utils::GetTick(). It's regular (8.33ms steps at 120Hz), which
        |now| isn't : this thread is woken up within 1 or 2ms.
    */
    UICocoaInterface *ui = static_cast<UICocoaInterface *>(arg);
    const uint64_t time  = outputTime->hostTime * timebase.numer / timebase.denom;

    ui->displayedIn(time - now->hostTime * timebase.numer / timebase.denom);

    if (outputTime->videoTimeScale > 0) {
        ui->refreshedEach(1e9 * outputTime->videoRefreshPeriod / outputTime->videoTimeScale * timebase.denom
                          / timebase.numer);
    }

    ui->displayTick(time);

    return kCVReturnSuccess;
}

void UICocoaInterface::startDisplayLink()
{
    this->wakeDisplay();

    CVDisplayLinkRef link = NULL;

    if (m_DisplayLink || getenv("NIDIUM_NO_DISPLAY_LINK") != nullptr) {
        return;
    }

    if (CVDisplayLinkCreateWithActiveCGDisplays(&link) != kCVReturnSuccess
        || link == NULL) {
        return;
    }

    m_DisplayLink = link;

    CVDisplayLinkSetOutputCallback(link, Nidium_displayLinkCallback, this);

    this->onDisplayChanged();
    this->startDisplayPacing();

    if (!this->isPacedByDisplay()
        || CVDisplayLinkStart(link) != kCVReturnSuccess) {
        this->stopDisplayLink();
    }
}

void UICocoaInterface::stopDisplayLink()
{
    CVDisplayLinkRef link = static_cast<CVDisplayLinkRef>(m_DisplayLink);

    if (!link) {
        return;
    }

    /* Returns once the callback isn't running anymore */
    CVDisplayLinkStop(link);
    CVDisplayLinkRelease(link);

    m_DisplayLink = nullptr;

    this->stopDisplayPacing();
}

/* The display link follows the refresh rate of the display the window is on */
void UICocoaInterface::onDisplayChanged()
{
    CVDisplayLinkRef link = static_cast<CVDisplayLinkRef>(m_DisplayLink);

    if (!link || !m_Win) {
        return;
    }

    NSWindow *window = NidiumCocoaWindow(m_Win);
    NSNumber *screen = [[[window screen] deviceDescription] objectForKey:@"NSScreenNumber"];

    if (screen) {
        CVDisplayLinkSetCurrentCGDisplay(link, [screen unsignedIntValue]);
    }
}

#pragma clang diagnostic pop

/*
    What a frame does has a deadline, which macOS can't guess : a thread that works a few milliseconds from time to time is put on
    the efficiency cores, and after a pause of a tenth of a second the first frames of a gesture took two or three times longer.
    Only while the user does something : an animation that never ends takes three times the energy on the other cores.
    The functions have the name of audio, what they were made public for.
    NIDIUM_NO_FRAME_DEADLINE=1 does without, to compare.
*/
static std::atomic<os_workgroup_interval_t> s_FrameInterval{ nullptr };

void UICocoaInterface::tickStarts()
{
    static const bool never      = getenv("NIDIUM_NO_FRAME_DEADLINE") != nullptr;
    static constexpr uint64_t kActs = 1000000000;

    /* A frame can wait in another one : a dialog of the system, that runs the loop */
    if (never || m_InFrameInterval) {
        return;
    }

    static dispatch_once_t once;

    /* Made by the first frame, not by the first gesture, and elsewhere : the first call takes 40 ms */
    dispatch_once(&once, ^{
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
            s_FrameInterval.store(AudioWorkIntervalCreate("org.nidium.frame", OS_CLOCK_MACH_ABSOLUTE_TIME, nullptr));
        });
    });

    /* The rest of the refresh is for the GPU */
    const uint64_t length = m_Refresh.load() * 3 / 4;

    if (length == 0 || m_ActedAt == 0 || Core::Utils::GetTick() > m_ActedAt + kActs) {
        /* (in it without a deadline, the thread is slower than out of it) */
        this->leaveFrameInterval();
        return;
    }

    os_workgroup_interval_t interval = s_FrameInterval.load();

    if (!interval || (!m_JoinedInterval && os_workgroup_join(interval, &m_IntervalToken) != 0)) {
        return;
    }

    const uint64_t now = mach_absolute_time();

    m_JoinedInterval  = true;
    m_InFrameInterval = os_workgroup_interval_start(interval, now, now + length, nullptr) == 0;
}

void UICocoaInterface::leaveFrameInterval()
{
    if (m_JoinedInterval) {
        m_JoinedInterval = false;
        os_workgroup_leave(s_FrameInterval.load(), &m_IntervalToken);
    }
}

void UICocoaInterface::tickEnds()
{
    if (m_InFrameInterval) {
        m_InFrameInterval = false;
        (void)os_workgroup_interval_finish(s_FrameInterval.load(), nullptr);
    }
}

void UICocoaInterface::stopApplication()
{
    [this->m_DragNSView setResponder:nil];
    this->disableSysTray();
    m_SystemMenu.deleteItems();

    UIInterface::stopApplication();
}

UICocoaInterface::UICocoaInterface() :
    SDLUIInterface(), m_StatusItem(NULL), m_DragNSView(nil)
{
    m_Wrapper = [[UICocoaInterfaceWrapper alloc] initWithUI:this];
}

UICocoaConsole *UICocoaInterface::getConsole(bool create, bool *created) {
#ifdef NIDIUM_DISABLE_UI_CONSOLE
    return nullptr;
#endif

    if (created) *created = false;
    if (this->m_Console == nullptr && create) {
        this->m_Console = new UICocoaConsole;

        if (created) *created = true;
    }
    return this->m_Console;
}

void UICocoaInterface::onWindowCreated()
{
    NSWindow *window = NidiumCocoaWindow(m_Win);

    m_DragNSView = [[DragNSView alloc] initWithFrame:NSMakeRect(0, 0, m_Width, m_Height)];
    [[window contentView] addSubview:this->m_DragNSView];

    this->patchSDLView([window contentView]);

    if (m_ScrollMonitor == nullptr) {
        m_ScrollMonitor = (void *)[NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskScrollWheel
                                                                        handler:^NSEvent *(NSEvent *event) {
            if ([event window] != window) {
                return event;
            }

            this->scrollWheelEvent(event);

            /* Not for SDL: it would scroll again */
            return nil;
        }];
    }

    [window setCollectionBehavior:
             NSWindowCollectionBehaviorFullScreenPrimary];

    [window setFrameAutosaveName:@"nidiumMainWindow"];
    if (NIDIUM_TITLEBAR_HEIGHT != 0) {
        [window setStyleMask:NSTexturedBackgroundWindowMask|NSTitledWindowMask];
    }
}

/*
    AppKit says everything a scroll view of the system knows: how far to scroll
    in points (the acceleration of the system is in it), the gesture it's a
    part of, and what follows it once the fingers left (the momentum, which the
    system sends as more events). SDL keeps a tenth of the distance and none of
    the rest, so the scrolls of the window are read here, before it gets them.
*/
void UICocoaInterface::scrollWheelEvent(void *nsevent)
{
    NSEvent *event = (NSEvent *)nsevent;
    NSView *view   = [[event window] contentView];
    NSPoint where  = [view convertPoint:[event locationInWindow] fromView:nil];
    double x = where.x, y = [view isFlipped] ? where.y : [view bounds].size.height - where.y;
    double dx, dy;

    if ([event hasPreciseScrollingDeltas]) {
        /* A trackpad, a Magic Mouse: points */
        dx = -[event scrollingDeltaX];
        dy = -[event scrollingDeltaY];
    } else {
        /* A wheel: what the system makes of its notches, in points too (10 for a line) */
        CGEventRef cg = [event CGEvent];
        double px = cg ? CGEventGetIntegerValueField(cg, kCGScrollWheelEventPointDeltaAxis2) : 0;
        double py = cg ? CGEventGetIntegerValueField(cg, kCGScrollWheelEventPointDeltaAxis1) : 0;

        if (px == 0 && py == 0) {
            px = [event scrollingDeltaX] * 10;
            py = [event scrollingDeltaY] * 10;
        }

        dx = -px;
        dy = -py;
    }

    NSEventPhase phase = [event phase], momentum = [event momentumPhase];
    int state = Frontend::InputEvent::kScrollState_move, flags = 0;

    if (momentum != NSEventPhaseNone) {
        flags = Frontend::InputEvent::kScrollFlag_Gesture | Frontend::InputEvent::kScrollFlag_Momentum;

        if (momentum == NSEventPhaseEnded || momentum == NSEventPhaseCancelled) {
            state = Frontend::InputEvent::kScrollState_end;
        }
    } else if (phase != NSEventPhaseNone) {
        flags = Frontend::InputEvent::kScrollFlag_Gesture;

        if (phase == NSEventPhaseMayBegin || phase == NSEventPhaseStationary) {
            /* Fingers that rest on the trackpad: nothing to scroll */
            return;
        } else if (phase == NSEventPhaseBegan) {
            state = Frontend::InputEvent::kScrollState_start;
        } else if (phase == NSEventPhaseEnded || phase == NSEventPhaseCancelled) {
            state = Frontend::InputEvent::kScrollState_end;
        }
    }

    this->scrollWheel(x, y - NIDIUM_TITLEBAR_HEIGHT, dx, dy, state, flags);
}

/* Made by "nidium build" : its bundle has its name and its icon */
static bool IsBuiltApplication()
{
    return [[NSBundle mainBundle] objectForInfoDictionaryKey:@"NidiumApplication"] != nil;
}

static void FindNamed(NSMenu *menu, NSMutableArray *found)
{
    for (NSMenuItem *item in menu.itemArray) {
        if ([item.title rangeOfString:@"Nidium"].location != NSNotFound) {
            [found addObject:@[ item, item.title ]];
        }

        if (item.submenu) {
            if ([item.submenu.title rangeOfString:@"Nidium"].location != NSNotFound) {
                [found addObject:@[ item.submenu, @"Nidium" ]];
            }
            FindNamed(item.submenu, found);
        }
    }
}

void UICocoaInterface::NameMenus(NSString *name)
{
    /* With the titles they had : another application can be next */
    static NSMutableArray *named = nil;

    if (!named) {
        named = [[NSMutableArray alloc] init];
        FindNamed([NSApp mainMenu], named);
    }

    for (NSArray *one in named) {
        NSString *title = [one[1] stringByReplacingOccurrencesOfString:@"NidiumOSX" withString:@"Nidium"];

        [one[0] setTitle:[title stringByReplacingOccurrencesOfString:@"Nidium" withString:name]];
    }
}

/*
    The name LaunchServices has for this process, which is the one of its bundle. There's no public
    function to change it : Chromium names its processes with this one. Looked for when it runs :
    without it, the name stays "Nidium".
*/
static void SetProcessName(NSString *name)
{
    typedef CFTypeRef (*GetASN)(void);
    typedef OSStatus (*SetInformation)(int session, CFTypeRef asn, CFStringRef key, CFTypeRef value,
                                       CFDictionaryRef *info);
    static const int kDefaultSession = -2;

    CFBundleRef services = CFBundleGetBundleWithIdentifier(CFSTR("com.apple.LaunchServices"));

    if (!services) {
        return;
    }

    GetASN getASN = reinterpret_cast<GetASN>(
        CFBundleGetFunctionPointerForName(services, CFSTR("_LSGetCurrentApplicationASN")));
    SetInformation setInformation = reinterpret_cast<SetInformation>(
        CFBundleGetFunctionPointerForName(services, CFSTR("_LSSetApplicationInformationItem")));
    CFStringRef *key = static_cast<CFStringRef *>(
        CFBundleGetDataPointerForName(services, CFSTR("_kLSDisplayNameKey")));
    CFTypeRef asn = getASN && setInformation && key ? getASN() : nullptr;

    if (asn) {
        setInformation(kDefaultSession, asn, *key, (CFStringRef)name, nullptr);
    }
}

void UICocoaInterface::setApplicationName(const char *name)
{
    if (IsBuiltApplication()) {
        return;
    }

    @autoreleasepool {
        NSString *title = name ? [NSString stringWithUTF8String:name] : nil;

        title = [title stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];

        if (title.length == 0) {
            title = @"Nidium";
        }

        SetProcessName(title);
        NameMenus(title);
    }
}

bool UICocoaInterface::canSetIcon() const
{
    return !IsBuiltApplication();
}

bool UICocoaInterface::setIcon(const char *data, size_t len)
{
    @autoreleasepool {
        NSImage *icon = nil;

        if (data) {
            icon = [[[NSImage alloc] initWithData:[NSData dataWithBytes:data length:len]] autorelease];

            if (!icon.valid) {
                return false;
            }
        }

        /* nil : the one of the bundle */
        [NSApp setApplicationIconImage:icon];
    }

    return true;
}

void UICocoaInterface::onNMLLoaded()
{
    SDLUIInterface::onNMLLoaded();

    /* The window of each application that is loaded gets what is dropped */
    if (m_NidiumCtx && m_NidiumCtx->getUI()) {
        [this->m_DragNSView setResponder:Binding::JSWindow::GetObject(m_NidiumCtx->getNJS())];
    }
}

void UICocoaInterface::hitRefresh()
{
    this->refreshApplication(true);
}

void UICocoaInterface::setTitleBarRGBAColor(uint8_t r, uint8_t g,
    uint8_t b, uint8_t a)
{
    NSWindow *window = NidiumCocoaWindow(m_Win);
    NSUInteger mask = [window styleMask];

    ndm_log(NDM_LOG_ERROR, "CocoaUI", "setting titlebar color");

    if ((mask & NSTexturedBackgroundWindowMask) == 0) {
        [window setStyleMask:mask|NSTexturedBackgroundWindowMask];
        [window setMovableByWindowBackground:NO];
        [window setOpaque:NO];
    }

    [window setBackgroundColor:[NSColor
        colorWithSRGBRed:((double)r)/255.
                   green:((double)g)/255.
                    blue:((double)b)/255.
                   alpha:((double)a)/255]];
}

void UICocoaInterface::initControls()
{
    NSWindow *window = NidiumCocoaWindow(m_Win);
    NSButton *close = [window standardWindowButton:NSWindowCloseButton];
    NSButton *min = [window standardWindowButton:NSWindowMiniaturizeButton];
    NSButton *max = [window standardWindowButton:NSWindowZoomButton];

    memset(&this->controls, 0, sizeof(CGRect));

    if (close) {
        this->controls.closeFrame = close.frame;
    }
    if (min) {
        this->controls.minFrame = min.frame;
    }
    if (max) {
        this->controls.zoomFrame = max.frame;
    }
}

void UICocoaInterface::setWindowControlsOffset(double x, double y)
{
    NSWindow *window = NidiumCocoaWindow(m_Win);
    NSButton *close = [window standardWindowButton:NSWindowCloseButton];
    NSButton *min = [window standardWindowButton:NSWindowMiniaturizeButton];
    NSButton *max = [window standardWindowButton:NSWindowZoomButton];

    if (close) {
        [close setFrame:CGRectMake(
            this->controls.closeFrame.origin.x+x,
            this->controls.closeFrame.origin.y-y,
            this->controls.closeFrame.size.width,
            this->controls.closeFrame.size.height)];
    }
    if (min) {
        [min setFrame:CGRectMake(
            this->controls.minFrame.origin.x+x,
            this->controls.minFrame.origin.y-y,
            this->controls.minFrame.size.width,
            this->controls.minFrame.size.height)];
    }
    if (max) {
        [max setFrame:CGRectMake(
            this->controls.zoomFrame.origin.x+x,
            this->controls.zoomFrame.origin.y-y,
            this->controls.zoomFrame.size.width,
            this->controls.zoomFrame.size.height)];
    }
}

/*
    A window without title bar (<titlebar>hidden</titlebar>) : what nidium draws fills it up to
    its top, the title bar is still there but shows nothing, and the three buttons of the system
    stay over the picture. The window is moved from what the application says, and only from
    there : the title bar that shows nothing is as wide as the window, and AppKit moves a window
    from its title bar whatever is drawn under it (a slider there moved the window). So the
    window isn't movable (applyTitleBar()), and a press where the application says so starts
    the move (Frontend::Context::isWindowDragAt(), the question the hit test of SDL asks).
*/
void UICocoaInterface::setTitleBarHidden(int buttonsX, int buttonsY)
{
    NSWindow *window = NidiumCocoaWindow(m_Win);

    m_TitleBarHidden = true;
    m_ButtonsX       = buttonsX;
    m_ButtonsY       = buttonsY;

    this->applyTitleBar();

    /* What is drawn has the size the application asked for : it was the window less its title bar */
    [window setContentSize:NSMakeSize(m_Width, m_Height)];

    /* AppKit puts the buttons back where it wants them at each change of size, and SDL the style of the window */
    for (NSNotificationName name in @[NSWindowDidResizeNotification, NSWindowDidExitFullScreenNotification,
                                      NSWindowDidEnterFullScreenNotification]) {
        [[NSNotificationCenter defaultCenter] addObserverForName:name object:window queue:nil
                                                      usingBlock:^(NSNotification *note) {
            this->applyTitleBar();
        }];
    }

    /*
        A press where the window is dragged from moves it, and isn't one for the application.
        Two presses there do what they do on a title bar : what the user chose in the settings
        of the system (zoom, minimize, nothing)
    */
    if (m_PressMonitor == nullptr) {
        m_PressMonitor = (void *)[NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskLeftMouseDown
                                                                       handler:^NSEvent *(NSEvent *event) {
            if ([event window] != window || !m_NidiumCtx) {
                return event;
            }

            NSPoint at     = [event locationInWindow];
            CGFloat height = [[window contentView] bounds].size.height;

            /* Not on one of the buttons, nor where a press is for the application */
            if ([[[[window contentView] superview] hitTest:at] isKindOfClass:[NSButton class]]
                || !m_NidiumCtx->isWindowDragAt(at.x, height - at.y)) {
                return event;
            }

            if ([event clickCount] != 2) {
                /* In full screen there is nowhere to move it to */
                if (([window styleMask] & NSWindowStyleMaskFullScreen) == 0) {
                    [window performWindowDragWithEvent:event];
                }

                return nil;
            }

            NSString *action = [[NSUserDefaults standardUserDefaults] stringForKey:@"AppleActionOnDoubleClick"];

            if ([action isEqualToString:@"Minimize"]) {
                [window performMiniaturize:nil];
            } else if (![action isEqualToString:@"None"]) {
                [window performZoom:nil];
            }

            return nil;
        }];
    }
}

/*
    AppKit has nothing public for the corners of a window that has a title bar (a borderless one has square corners, but
    no buttons). It asks the window for their shape, an image that is stretched over it : -[NSWindow _cornerMask],
    private, which the class of the windows of SDL then overrides. If a macOS hasn't it anymore, they stay round.
*/
void UICocoaInterface::setSquareCorners(bool square)
{
    if (square == m_SquareCorners || !m_Win) {
        return;
    }

    static const char kSquare = 0;
    static bool overridden    = false;

    NSWindow *window = NidiumCocoaWindow(m_Win);
    SEL mask         = NSSelectorFromString(@"_cornerMask");
    SEL changed      = NSSelectorFromString(@"_cornerMaskChanged");

    if (![window respondsToSelector:mask] || ![window respondsToSelector:changed]) {
        ndm_log(NDM_LOG_WARN, "CocoaUI", "<corners>: this macOS can't have a window with square corners");
        return;
    }

    if (!overridden) {
        using Mask = id (*)(id, SEL);

        Class type          = [window class];
        const Mask original = reinterpret_cast<Mask>(class_getMethodImplementation(type, mask));
        NSImage *full       = [[NSImage imageWithSize:NSMakeSize(1, 1)
                                        flipped:NO
                                 drawingHandler:^BOOL(NSRect rect) {
                                     [[NSColor blackColor] set];
                                     NSRectFill(rect);
                                     return YES;
                                 }] retain];

        class_replaceMethod(type, mask, imp_implementationWithBlock(^id(id self) {
            return objc_getAssociatedObject(self, &kSquare) ? full : original(self, mask);
        }), "@@:");
        overridden = true;
    }

    m_SquareCorners = square;
    objc_setAssociatedObject(window, &kSquare, square ? @YES : nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(window, changed);
}

/*
    AppKit resizes a window from a few points around its edges, inside too, and from more at its corners. It only knows of the
    presses that setTitleBarHidden() lets go : a bar that moves the window is at the top of it, up to the corners.
    Nothing public says how far : measured on macOS 27 (notes/applications.md)
*/
bool UICocoaInterface::isResizeEdge(double x, double y)
{
    static const double kEdge = 3, kCorner = 16, kCornerDepth = 9;

    if (!m_TitleBarHidden || !m_Win) {
        return false;
    }

    NSWindow *window             = NidiumCocoaWindow(m_Win);
    const NSWindowStyleMask mask = [window styleMask];

    if ((mask & NSWindowStyleMaskResizable) == 0
        || (mask & NSWindowStyleMaskFullScreen) != 0) {
        return false;
    }

    const NSSize size = [[window contentView] bounds].size;
    const double dx = std::min(x, size.width - x), dy = std::min(y, size.height - y);
    const double near = std::min(dx, dy), far = std::max(dx, dy);

    return near < kEdge || (near < kCornerDepth && far < kCorner);
}

void UICocoaInterface::applyTitleBar()
{
    if (!m_TitleBarHidden || !m_Win) {
        return;
    }

    NSWindow *window = NidiumCocoaWindow(m_Win);

    if (([window styleMask] & NSWindowStyleMaskFullSizeContentView) == 0) {
        [window setStyleMask:[window styleMask] | NSWindowStyleMaskFullSizeContentView];
    }

    [window setTitlebarAppearsTransparent:YES];
    [window setTitleVisibility:NSWindowTitleHidden];
    /* Not from its title bar, which is over what the application draws : see setTitleBarHidden() */
    [window setMovable:NO];

    /* In full screen the system has its own bar, which comes down from the top of the display */
    if (([window styleMask] & NSWindowStyleMaskFullScreen) != 0) {
        this->setTitleBarArea(0, 0, 0, 0);
        return;
    }

    NSButton *close = [window standardWindowButton:NSWindowCloseButton];
    NSButton *mini  = [window standardWindowButton:NSWindowMiniaturizeButton];
    NSButton *zoom  = [window standardWindowButton:NSWindowZoomButton];
    NSView *bar     = [close superview];
    NSView *holder  = [bar superview];

    if (!close || !mini || !zoom || !bar || !holder) {
        return;
    }

    const BOOL none = m_TitleBarButtons == kTitleBarButtons_None;

    for (NSButton *button in @[close, mini, zoom]) {
        [button setHidden:none];
    }

    /* What they leave, with as much after them as before */
    auto leave = [&] {
        const CGFloat width = [[window contentView] bounds].size.width;
        const CGFloat x     = none ? 0 : NSMaxX([zoom frame]) + NSMinX([close frame]);

        this->setTitleBarArea(x, 0, width - x, [holder frame].size.height);
    };

    if (m_ButtonsX < 0 || m_ButtonsY < 0) {
        leave();
        return;
    }

    /*
        The buttons are in the title bar, which is made as high as it takes for them to be
        |m_ButtonsY| under the top of the window, in its middle
    */
    CGFloat side    = [close frame].size.height;
    CGFloat height  = side + 2 * m_ButtonsY;
    CGFloat spacing = [mini frame].origin.x - [close frame].origin.x;
    NSRect frame    = [holder frame];

    frame.size.height = height;
    frame.origin.y    = [window frame].size.height - height;
    [holder setFrame:frame];

    int n = 0;

    for (NSButton *button in @[close, mini, zoom]) {
        [button setFrameOrigin:NSMakePoint(m_ButtonsX + spacing * n++, (height - side) / 2)];
    }

    leave();
}

void UICocoaInterface::openFileDialog(const char *files[],
    void (*cb)(void *nof, const char *lst[], uint32_t len), void *arg, int flags)
{
    NSOpenPanel* openDlg = [NSOpenPanel openPanel];

    if (files != NULL) {
        NSMutableArray *fileTypesArray = [NSMutableArray arrayWithCapacity:0];

        for (int i = 0; files[i] != NULL; i++) {
            /* UTF-8, as saveFileDialog() does : addObject: raises for the nil that ASCII
               answered with for any extension that isn't of it */
            NSString *type = [NSString stringWithUTF8String:files[i]];

            if (type) {
                [fileTypesArray addObject:type];
            }
        }
        /*
            Never an empty one : "If you specify an empty array for this parameter, the Save
            panel raises an exception" (the documentation of allowedFileTypes), and nil, which
            is not setting it at all, is what means every type. window.openFileDialog([], cb)
            reaches this : an array of JS that is empty isn't null, so JS_openFileDialog()
            hands over a list of one NULL rather than no list, and the loop above adds nothing.
            Windows answers the same question the same way (WindowsUIInterface.cpp:895).
        */
        if (fileTypesArray.count > 0) {
            [openDlg setAllowedFileTypes:fileTypesArray];
        }
    }

    [openDlg setCanChooseFiles:(flags & kOpenFile_CanChooseFile ? YES : NO)];
    [openDlg setCanChooseDirectories:(flags & kOpenFile_CanChooseDir ? YES : NO)];
    [openDlg setAllowsMultipleSelection:(flags & kOpenFile_AlloMultipleSelection ? YES : NO)];

    //[openDlg runModal];

    // TODO: set a flag so that nidium can't be refreshed and unset after the block is called

    [openDlg beginSheetModalForWindow:NidiumCocoaWindow(m_Win) completionHandler:^(NSInteger result) {
        if (result != NSFileHandlingPanelOKButton) {
            cb(arg, NULL, 0);
            return;
        }

        /*
            Copies of its own, as Linux and Windows give : what UTF8String answers belongs to a
            string that is autoreleased, and it was handed to JS as it was. -path, not
            -relativePath, which is the one of a URL that has a base and nil for the rest
            (2026-12-31).
        */
        std::vector<std::string> paths;

        for (NSURL *url in openDlg.URLs) {
            const char *path = [[url path] UTF8String];

            if (path) {
                paths.push_back(path);
            }
        }

        std::vector<const char *> lst;

        for (const std::string &path : paths) {
            lst.push_back(path.c_str());
        }

        cb(arg, lst.empty() ? nullptr : lst.data(), static_cast<uint32_t>(lst.size()));
    }];

    this->makeMainGLCurrent();
}

void UICocoaInterface::saveFileDialog(const SaveFileOptions &options, std::function<void(const char *path)> done)
{
    NSWindow *window   = NidiumCocoaWindow(m_Win);
    NSSavePanel *panel = [NSSavePanel savePanel];

    if (!options.types.empty()) {
        NSMutableArray *types = [NSMutableArray arrayWithCapacity:options.types.size()];

        for (const std::string &type : options.types) {
            NSString *nstype = [NSString stringWithUTF8String:type.c_str()];

            if (nstype) {
                [types addObject:nstype];
            }
        }
        /* The panel adds the first one, and asks about the name it then has. Not an empty
           list, which raises, as openFileDialog() above says */
        if (types.count > 0) {
            [panel setAllowedFileTypes:types];
        }
    }
    if (!options.name.empty()) {
        [panel setNameFieldStringValue:[NSString stringWithUTF8String:options.name.c_str()]];
    }
    if (!options.directory.empty()) {
        [panel setDirectoryURL:[NSURL fileURLWithPath:[NSString stringWithUTF8String:options.directory.c_str()]
                                          isDirectory:YES]];
    }
    [panel setCanCreateDirectories:YES];
    [panel setExtensionHidden:NO];

    [panel beginSheetModalForWindow:window completionHandler:^(NSModalResponse result) {
        done(result == NSModalResponseOK ? [[[panel URL] path] UTF8String] : nullptr);
    }];

    this->makeMainGLCurrent();
}

static void LogException(NSException *exception, const char *what)
{
    fprintf(stderr, "%s : %s: %s\n%s\n", what, [exception.name UTF8String],
            exception.reason ? [exception.reason UTF8String] : "",
            [[exception.callStackSymbols componentsJoinedByString:@"\n"] UTF8String]);
}

/*
    The loop of nidium runs in a block that AppKit called, and AppKit catches
    the exceptions of what it calls : one that went up to it ended the loop
    and left the window there, that nothing drew nor answered anymore. One
    that AppKit throws while it handles an event costs this event (it's what
    its own loop does). From anywhere else, what it went through (the JS
    engine, a frame half drawn) isn't in a known state : the application ends,
    and says why.
*/
bool UICocoaInterface::nextEvent(SDL_Event *event)
{
    @try {
        return SDLUIInterface::nextEvent(event);
    } @catch (NSException *exception) {
        LogException(exception, "Exception while an event was handled");
        return false;
    }
}

void UICocoaInterface::run(void (^block)(void))
{
    @try {
        block();
    } @catch (NSException *exception) {
        LogException(exception, "The application ends on an exception");
        Core::Utils::Exit(1);
    }
}

/* The event that ends the wait of waitAtRest() when the loop of nidium has something to do */
static const short kLoopEvent = 0x6e64;

static bool IsLoopEvent(NSEvent *event)
{
    return event && event.type == NSEventTypeApplicationDefined && event.subtype == kLoopEvent;
}

static void LoopReadable(CFFileDescriptorRef fd, CFOptionFlags types, void *info)
{
    [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                        location:NSZeroPoint
                                   modifierFlags:0
                                       timestamp:0
                                    windowNumber:0
                                         context:nil
                                         subtype:kLoopEvent
                                           data1:0
                                           data2:0]
             atStart:YES];
}

void UICocoaInterface::runLoop()
{
    /*
        The frames (and the events of the system, read at each of them) are
        paced by the display. The timer takes over when it stops.
    */
    this->startDisplayLink();

    this->startEventsTimer();
    this->runTurns();
}

/*
    A turn has its own pool : this never goes back to the loop of AppKit, which has the only other one.
    What Metal gives (each command buffer, each encoder) would stay until the end.
*/
int64_t UICocoaInterface::loopTurn(int64_t next)
{
    @autoreleasepool {
        if (m_DisplayIdle && next > 0) {
            this->waitAtRest(next);
            next = 0;
        }

        return SDLUIInterface::loopTurn(next);
    }
}

/*
    The events of the system come from the run loop of this thread, which the loop of nidium isn't : they are
    asked at each refresh of the display. At rest nothing refreshes, so it's the run loop that waits, with
    what the loop of nidium waits for (a socket, APE_loop_wakeup()) as one of its sources, and its next timer
    as the limit.
*/
bool UICocoaInterface::restDisplay()
{
    if (m_LoopFD == nullptr) {
        CFFileDescriptorRef fd = CFFileDescriptorCreate(kCFAllocatorDefault, APE_loop_fd(m_Gnet), false,
                                                        LoopReadable, nullptr);

        if (fd == nullptr) {
            return false;
        }

        CFRunLoopSourceRef source = CFFileDescriptorCreateRunLoopSource(kCFAllocatorDefault, fd, 0);

        CFRunLoopAddSource(CFRunLoopGetMain(), source, kCFRunLoopDefaultMode);
        CFRelease(source);
        m_LoopFD = fd;
    }

    if (m_DisplayLink) {
        CVDisplayLinkStop(static_cast<CVDisplayLinkRef>(m_DisplayLink));
    }

    /* No tick will do it */
    this->leaveFrameInterval();

    return true;
}

void UICocoaInterface::wakeDisplay()
{
    const bool idle = m_DisplayIdle;

    SDLUIInterface::wakeDisplay();

    if (!idle || !m_DisplayLink) {
        return;
    }

    CVDisplayLinkStart(static_cast<CVDisplayLinkRef>(m_DisplayLink));
    /* What woke it is shown now, not at the first refresh the link tells */
    this->displayTick(Core::Utils::GetTick() + m_DisplayedIn.load());
}

void UICocoaInterface::waitAtRest(int64_t timeout)
{
    /* For what AppKit calls while it waits : JS can run (openFileDialog()) */
    LoopTurn turn(m_Gnet);
    NSEvent *event = nil;

    CFFileDescriptorEnableCallBacks(static_cast<CFFileDescriptorRef>(m_LoopFD), kCFFileDescriptorReadCallBack);

    @try {
        event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                   untilDate:[NSDate dateWithTimeIntervalSinceNow:timeout / 1e9]
                                      inMode:NSDefaultRunLoopMode
                                     dequeue:NO];

        if (IsLoopEvent(event)) {
            [NSApp nextEventMatchingMask:NSEventMaskApplicationDefined
                               untilDate:[NSDate distantPast]
                                  inMode:NSDefaultRunLoopMode
                                 dequeue:YES];
            return;
        }
    } @catch (NSException *exception) {
        LogException(exception, "Exception while the application waited");
        return;
    }

    if (event) {
        /* Left where it is, for pollEvents() */
        this->wakeDisplay();
    }
}

void UICocoaInterface::setWindowFrame(int x, int y, int w, int h)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSWindow *nswindow = NidiumCocoaWindow(m_Win);

    this->m_Width = w;
    this->m_Height = h;
    CGRect oldframe = [nswindow frame];

    int screen_width, screen_height;
    if (x == NIDIUM_WINDOWPOS_CENTER_MASK || y == NIDIUM_WINDOWPOS_CENTER_MASK) {
        this->getScreenSize(&screen_width, &screen_height);

        if (x == NIDIUM_WINDOWPOS_CENTER_MASK) {
            x = (screen_width - w) / 2;
        }
        if (y == NIDIUM_WINDOWPOS_CENTER_MASK) {
            y = (screen_height - h) / 2;
        }
    }

    if (x == NIDIUM_WINDOWPOS_UNDEFINED_MASK) {
        x = oldframe.origin.x;
    }
    if (y == NIDIUM_WINDOWPOS_UNDEFINED_MASK) {
        y = oldframe.origin.y;
    }

    CGRect newframe = [nswindow frameRectForContentRect:CGRectMake(x, y, w, h)];
    [nswindow setFrame:newframe display:YES];

    [pool drain];
}



void UICocoaInterface::patchSDLView(NSView *sdlview)
{
    /* "SDL3View", the class of the content view of the windows of SDL */
    Class SDLView = [sdlview class];
    Method drawRectNewMeth = class_getInstanceMethod([NidiumDrawRectResponder class], @selector(drawRect:));
    IMP drawRectNewImp = method_getImplementation(drawRectNewMeth);
    const char *types = method_getTypeEncoding(drawRectNewMeth);

    class_replaceMethod(SDLView, @selector(drawRect:), drawRectNewImp, types);

    NSPointer *idthis = [[NSPointer alloc] initWithPtr:this];

    objc_setAssociatedObject(sdlview, drawRect_Associated_obj, idthis, OBJC_ASSOCIATION_RETAIN_NONATOMIC);

    [idthis release];
}

void UICocoaInterface::enableSysTray(const void *imgData,
    size_t imageDataSize)
{

    this->renderSystemTray();
}

void UICocoaInterface::disableSysTray()
{
    if (!m_StatusItem) {
        return;
    }
    [[NSStatusBar systemStatusBar] removeStatusItem:m_StatusItem];
    [m_StatusItem release];

    m_StatusItem = NULL;
}

void UICocoaInterface::quit()
{
    Binding::JSNode::Exiting();
    this->stopDisplayLink();
    this->stopApplication();
    this->shutdownWindowSystem();
    [[NSApplication sharedApplication] terminate:nil];
}

void UICocoaInterface::hideWindow()
{
    if (!m_Hidden) {
        m_Hidden = true;
        SDL_HideWindow(m_Win);

        /* Hide the Application (Dock, etc...) */
        [NSApp setActivationPolicy: NSApplicationActivationPolicyAccessory];

        /* Nothing to draw : no need to wake up at each refresh */
        this->stopDisplayLink();

        APE_timer_setlowresolution(this->m_Gnet, 1);
    }
}

void UICocoaInterface::showWindow()
{
    if (m_Hidden) {
        m_Hidden = false;
        SDL_ShowWindow(m_Win);

        [NSApp setActivationPolicy: NSApplicationActivationPolicyRegular];

        APE_timer_setlowresolution(this->m_Gnet, 0);

        this->startDisplayLink();
    }
}

void UICocoaInterface::renderSystemTray()
{
    SystemMenuItem *item = m_SystemMenu.items();
    if (!item) {
        return;
    }

    if (!m_StatusItem) {
        m_StatusItem = [[[NSStatusBar systemStatusBar] statusItemWithLength:NSVariableStatusItemLength] retain];
        m_StatusItem.highlightMode = YES;

        size_t icon_len, icon_width, icon_height;
        const uint8_t *icon_custom = m_SystemMenu.getIcon(&icon_len,
                                        &icon_width, &icon_height);

        NSImage *icon;

        if (!icon_len || !icon_custom) {
            /* A copy : its size is changed, and the Dock has this one */
            icon = [[[NSApp applicationIconImage] copy] autorelease];
            [icon setSize: NSMakeSize(20.0, 20.0)];
        } else {

            NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:(unsigned char **)&icon_custom
                                                                            pixelsWide:icon_width
                                                                            pixelsHigh:icon_height
                                                                            bitsPerSample:8
                                                                            samplesPerPixel:4
                                                                            hasAlpha:YES
                                                                            isPlanar:NO
                                                                            colorSpaceName:NSDeviceRGBColorSpace
                                                                            bitmapFormat:NSAlphaNonpremultipliedBitmapFormat
                                                                            bytesPerRow:icon_width*4
                                                                            bitsPerPixel:32];

            icon = [[[NSImage alloc] initWithSize:NSMakeSize(32.f, 32.f)] autorelease];

            [icon addRepresentation:rep];
        }
        m_StatusItem.image = icon;
    }

    NSMenu *stackMenu = [m_Wrapper renderSystemTray];

    [m_StatusItem setMenu:stackMenu];
}

void UICocoaInterface::setupWindow()
{
#if NIDIUM_ENABLE_HIDPI
    NSWindow *window = NidiumCocoaWindow(m_Win);

    NSView *openglview = [window contentView];
    [openglview setWantsBestResolutionOpenGLSurface:YES];
#endif
}

/*
    A cursor of AppKit that SDL doesn't have (the hands), as a cursor of SDL :
    its image at the two scales
*/
static SDL_Cursor *CursorOfAppKit(NSCursor *cursor)
{
    NSImage *image    = [cursor image];
    NSSize size       = [image size];
    SDL_Surface *base = nullptr;

    for (int scale = 1; scale <= 2; scale++) {
        int width = static_cast<int>(size.width) * scale, height = static_cast<int>(size.height) * scale;

        if (width <= 0 || height <= 0) {
            return nullptr;
        }

        SDL_Surface *surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);

        if (!surface) {
            break;
        }

        NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
            pixelsWide:width pixelsHigh:height bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
            colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:width * 4 bitsPerPixel:32];

        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithBitmapImageRep:rep]];
        [image drawInRect:NSMakeRect(0, 0, width, height) fromRect:NSZeroRect
                operation:NSCompositingOperationCopy fraction:1.0];
        [NSGraphicsContext restoreGraphicsState];

        /* The colors of AppKit are multiplied by their alpha, the ones of SDL aren't */
        const uint8_t *from = [rep bitmapData];

        for (int y = 0; y < height; y++) {
            uint8_t *to = static_cast<uint8_t *>(surface->pixels) + y * surface->pitch;

            for (int x = 0; x < width; x++, from += 4, to += 4) {
                uint8_t alpha = from[3];

                for (int c = 0; c < 3; c++) {
                    to[c] = alpha ? static_cast<uint8_t>(nidium_min(from[c] * 255 / alpha, 255)) : 0;
                }

                to[3] = alpha;
            }
        }

        [rep release];

        if (!base) {
            base = surface;
        } else {
            SDL_AddSurfaceAlternateImage(base, surface);
            SDL_DestroySurface(surface);
        }
    }

    if (!base) {
        return nullptr;
    }

    NSPoint hot = [cursor hotSpot];
    SDL_Cursor *out = SDL_CreateColorCursor(base, static_cast<int>(hot.x), static_cast<int>(hot.y));

    SDL_DestroySurface(base);

    return out;
}

/*
    The cursor is the one of SDL : its view has a cursor rectangle, so a
    cursor that AppKit is given directly ([NSCursor set]) only lasts until
    the rectangles are looked at again (the window resized, the mouse back
    in it).
*/
void UICocoaInterface::setSystemCursor(CURSOR_TYPE cursorvalue)
{
    static SDL_Cursor *cursors[UIInterface::HIDDEN + 1] = {};

    if (cursorvalue == UIInterface::HIDDEN) {
        this->hideCursor(true);
        return;
    }

    this->hideCursor(false);

    SDL_Cursor *cursor = cursors[cursorvalue];

    if (!cursor) {
        switch(cursorvalue) {
            case UICocoaInterface::BEAM:
                cursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_TEXT);
                break;
            case UICocoaInterface::CROSS:
                cursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_CROSSHAIR);
                break;
            case UICocoaInterface::POINTING:
                cursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
                break;
            case UICocoaInterface::CLOSEDHAND:
                cursor = CursorOfAppKit([NSCursor closedHandCursor]);
                break;
            case UICocoaInterface::OPENHAND:
                cursor = CursorOfAppKit([NSCursor openHandCursor]);
                break;
            case UICocoaInterface::RESIZELEFT:
            case UICocoaInterface::RESIZERIGHT:
            case UICocoaInterface::RESIZELEFTRIGHT:
                cursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_EW_RESIZE);
                break;
            case UICocoaInterface::RESIZEUP:
            case UICocoaInterface::RESIZEDOWN:
            case UICocoaInterface::RESIZEUPDOWN:
                cursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_NS_RESIZE);
                break;
            default:
                break;
        }

        if (!cursor) {
            cursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
        }

        cursors[cursorvalue] = cursor;
    }

    if (cursor) {
        SDL_SetCursor(cursor);
    }
}

} // namespace Interface
} // namespace Nidium

