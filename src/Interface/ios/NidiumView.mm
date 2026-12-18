/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#import "NidiumView.h"

#import <QuartzCore/QuartzCore.h>

#include <math.h>
#include <string>

#include "Frontend/InputHandler.h"
#include "Interface/TouchScroll.h"
#include "UIKitUIInterface.h"

/* The file is built without ARC : what is kept is retained by hand */

using Nidium::Frontend::InputEvent;
using Nidium::Interface::UIInterface;
using Nidium::Interface::UIKitUIInterface;
using Nidium::Interface::TouchScroll;

// {{{ Keys
/*
    The keyCode of the DOM and its location (KeyboardEvent) of a key, from its
    usage of USB (UIKey.keyCode : where it is, not what it types). The letters
    and the digits are the ones the layout types (an A of AZERTY is where Q is
    on QWERTY), see KeyCode().
*/
static int HIDToDOM(long usage, int *location)
{
    *location = 0;

    if (usage >= 0x04 && usage <= 0x1D) {
        return 'A' + static_cast<int>(usage - 0x04);
    }
    if (usage >= 0x1E && usage <= 0x26) {
        return '1' + static_cast<int>(usage - 0x1E);
    }
    if (usage >= 0x3A && usage <= 0x45) {
        return 112 + static_cast<int>(usage - 0x3A); /* F1-F12 */
    }
    if (usage >= 0x68 && usage <= 0x73) {
        return 124 + static_cast<int>(usage - 0x68); /* F13-F24 */
    }
    if (usage >= 0x59 && usage <= 0x61) {
        *location = 3;
        return 97 + static_cast<int>(usage - 0x59); /* keypad 1-9 */
    }

    switch (usage) {
        case 0x27: return '0';
        case 0x28: return 13;  /* return */
        case 0x29: return 27;  /* escape */
        case 0x2A: return 8;   /* delete (backspace) */
        case 0x2B: return 9;   /* tab */
        case 0x2C: return 32;  /* space */
        case 0x2D: return 189; /* - */
        case 0x2E: return 187; /* = */
        case 0x2F: return 219; /* [ */
        case 0x30: return 221; /* ] */
        case 0x31: return 220; /* \ */
        case 0x33: return 186; /* ; */
        case 0x34: return 222; /* ' */
        case 0x35: return 192; /* ` */
        case 0x36: return 188; /* , */
        case 0x37: return 190; /* . */
        case 0x38: return 191; /* / */
        case 0x39: return 20;  /* caps lock */
        case 0x46: return 44;  /* print screen */
        case 0x47: return 145; /* scroll lock */
        case 0x48: return 19;  /* pause */
        case 0x49: return 45;  /* insert */
        case 0x4A: return 36;  /* home */
        case 0x4B: return 33;  /* page up */
        case 0x4C: return 46;  /* delete (forward) */
        case 0x4D: return 35;  /* end */
        case 0x4E: return 34;  /* page down */
        case 0x4F: return 39;  /* right */
        case 0x50: return 37;  /* left */
        case 0x51: return 40;  /* down */
        case 0x52: return 38;  /* up */
        case 0x53: return 144; /* num lock */
        case 0x65: return 93;  /* application */
    }

    *location = 3;

    switch (usage) {
        case 0x54: return 111; /* keypad / */
        case 0x55: return 106; /* keypad * */
        case 0x56: return 109; /* keypad - */
        case 0x57: return 107; /* keypad + */
        case 0x58: return 13;  /* keypad enter */
        case 0x62: return 96;  /* keypad 0 */
        case 0x63: return 110; /* keypad . */
    }

    *location = usage >= 0xE4 ? 2 : 1;

    switch (usage) {
        case 0xE0:
        case 0xE4: return 17; /* control */
        case 0xE1:
        case 0xE5: return 16; /* shift */
        case 0xE2:
        case 0xE6: return 18; /* option */
        case 0xE3:
        case 0xE7: return 91; /* command */
    }

    *location = 0;

    return 0;
}

static int KeyCode(UIKey *key, int *location)
{
    NSString *typed = key.charactersIgnoringModifiers;

    /* A letter or a digit is the one the layout types there */
    if (typed.length == 1) {
        unichar c = [typed characterAtIndex:0];

        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            *location = 0;
            return toupper(c);
        }
    }

    return HIDToDOM(static_cast<long>(key.keyCode), location);
}

static int KeyModifiers(UIKeyModifierFlags flags, int code)
{
    int mods = 0;

    if ((flags & UIKeyModifierShift) || code == 16) {
        mods |= InputEvent::kKeyModifier_Shift;
    }
    if ((flags & UIKeyModifierAlternate) || code == 18) {
        mods |= InputEvent::kKeyModifier_Alt;
    }
    if ((flags & UIKeyModifierControl) || code == 17) {
        mods |= InputEvent::kKeyModifier_Control;
    }
    if ((flags & UIKeyModifierCommand) || code == 91) {
        mods |= InputEvent::kKeyModifier_Meta;
    }

    return mods;
}
// }}}

// {{{ NidiumKeys
/* What a key types, without a shortcut (command, control) : nil for the ones that type nothing */
static NSString *KeyText(UIKey *key)
{
    /*
        The keys that type nothing have a name instead ("UIKeyInputUpArrow", "UIKeyInputEscape"...),
        or a character of the private use of AppKit
    */
    NSString *typed = key.characters;

    if (typed.length == 0 || [typed hasPrefix:@"UIKeyInput"]
        || (key.modifierFlags & (UIKeyModifierCommand | UIKeyModifierControl))) {
        return nil;
    }

    unichar first = [typed characterAtIndex:0];

    if (first < 32 || first == 127 || (first >= 0xF700 && first <= 0xF8FF)) {
        return nil;
    }

    return typed;
}

/* The modifiers and caps lock don't repeat */
static bool KeyRepeats(int code)
{
    return code != 16 && code != 17 && code != 18 && code != 20 && code != 91 && code != 92 && code != 93;
}

/*
    A key held repeats after kRepeatDelay, every kRepeatInterval : what macOS does by default
    (UIKit has no setting, and repeats nothing a view takes itself)
*/
static const NSTimeInterval kRepeatDelay    = 0.5;
static const NSTimeInterval kRepeatInterval = 1.0 / 30;

@implementation NidiumKeys
{
    NidiumView *m_View; /* Not retained : it owns this */
    /* What the system gets of what was pressed (in a field, what types) */
    NSMutableSet<UIPress *> *m_System;
    /* The key that repeats (not retained : only compared), and with what */
    NSTimer *m_Repeat;
    UIPress *m_RepeatPress;
    int m_RepeatCode, m_RepeatLocation, m_RepeatMods;
}

- (instancetype)initWithView:(NidiumView *)view
{
    self = [super init];

    if (self) {
        m_View   = view;
        m_System = [[NSMutableSet alloc] init];
    }

    return self;
}

- (void)dealloc
{
    [self stop];
    [m_System release];
    [super dealloc];
}

- (void)stop
{
    [m_Repeat invalidate];
    [m_Repeat release];
    m_Repeat = nil;
}

- (void)repeatAfter:(NSTimeInterval)delay
{
    [self stop];

    m_Repeat = [[NSTimer timerWithTimeInterval:delay target:self selector:@selector(repeat:) userInfo:nil
                                       repeats:delay == kRepeatInterval] retain];
    [[NSRunLoop mainRunLoop] addTimer:m_Repeat forMode:NSRunLoopCommonModes];
}

- (void)repeat:(NSTimer *)timer
{
    /* stop() releases it while it fires */
    [[timer retain] autorelease];

    UIKitUIInterface *ui = m_View.ui;
    int code = m_RepeatCode, location = m_RepeatLocation, mods = m_RepeatMods;

    if (ui) {
        ui->queueEvent([ui, code, location, mods] { ui->keyEvent(code, location, mods, true, false); });
    }

    if (timer.timeInterval != kRepeatInterval) {
        /* The delay is over */
        [self repeatAfter:kRepeatInterval];
    }
}

- (NSSet<UIPress *> *)began:(NSSet<UIPress *> *)presses inField:(BOOL)field composing:(BOOL)composing
{
    UIKitUIInterface *ui    = m_View.ui;
    NSMutableSet *others = [NSMutableSet set];

    for (UIPress *press in presses) {
        UIKey *key = press.key;

        /*
            What the field gave to the system goes up the responders (the view is the next one) :
            the system only composes what none of them took
        */
        if (!key || !ui || (!field && [m_System containsObject:press])) {
            [others addObject:press];
            continue;
        }

        int location = 0;
        int code     = KeyCode(key, &location);
        int mods     = KeyModifiers(key.modifierFlags, code);

        ui->queueEvent([ui, code, location, mods] { ui->keyEvent(code, location, mods, false, false); });

        NSString *typed = KeyText(key);

        if (field && (typed || composing)) {
            /*
                In a field the system gets what types (it composes, corrects, repeats it : the text
                comes to the field, NidiumTextInput), and every key while it composes
            */
            [m_System addObject:press];
            [others addObject:press];
            continue;
        }

        if (typed) {
            std::string text = typed.UTF8String;

            ui->queueEvent([ui, text] { ui->textInput(text.c_str()); });
        }

        if (KeyRepeats(code)) {
            /* The last key pressed repeats, as on the other platforms */
            m_RepeatCode     = code;
            m_RepeatLocation = location;
            m_RepeatMods     = mods;
            m_RepeatPress    = press;
            [self repeatAfter:kRepeatDelay];
        }
    }

    return others;
}

- (NSSet<UIPress *> *)ended:(NSSet<UIPress *> *)presses inField:(BOOL)field
{
    UIKitUIInterface *ui    = m_View.ui;
    NSMutableSet *others = [NSMutableSet set];

    for (UIPress *press in presses) {
        UIKey *key = press.key;

        if (press == m_RepeatPress) {
            [self stop];
            m_RepeatPress = nil;
        }

        if ([m_System containsObject:press]) {
            /* It goes up to the view, which lets it go (and forgets it) */
            [others addObject:press];

            if (!field) {
                [m_System removeObject:press];
                continue;
            }
        }

        if (!key || !ui) {
            [others addObject:press];
            continue;
        }

        int location = 0;
        int code     = KeyCode(key, &location);
        int mods     = KeyModifiers(key.modifierFlags, code);

        ui->queueEvent([ui, code, location, mods] { ui->keyEvent(code, location, mods, false, true); });
    }

    return others;
}

@end
// }}}

// {{{ NidiumView
/*
    What goes on once a finger that scrolled left is what a UIScrollView does, as
    every list of the system : its gesture is the one of the finger (its pan
    recognizer is on this view, it never takes a touch from the application), and
    what it moves by while it decelerates is what nidium scrolls by. Whether the
    finger scrolled or dragged, and the scroll while it's down, are nidium's
    (TouchScroll). The scroll view has an area that has no end for it : it's put
    back in the middle once it stopped.
*/
static const CGFloat kScrollArea = 1e7;
/* How long after the momentum ended a finger that comes down still only stops it (seconds) */
static const CFTimeInterval kCaughtAfter = 0.15;

@implementation NidiumView
{
    /* The touch that is a mouse for the application (the first one), and where it was */
    UITouch *m_Primary;
    CGPoint m_PrimaryAt;
    UIScrollView *m_Scroller;
    /* Where it was when it was last told, and whether it decelerates after a finger */
    CGPoint m_ScrollerAt;
    BOOL m_Momentum;
    /* When the momentum of the system ended by itself : a finger just after still catches it */
    CFTimeInterval m_MomentumEndedAt;
    NidiumKeys *m_Keys;
    /* How much of the bottom the keyboard of the screen covers, in points */
    CGFloat m_Keyboard;
    /*
        While it moves : a view that moves as it does (its duration, its curve), whose place is
        read at each frame (keyboardStep), and where it goes
    */
    UIView *m_KeyboardTracker;
    CGFloat m_KeyboardFrom, m_KeyboardTarget;
    BOOL m_KeyboardMoves;
    /* Its animation is there (it starts after the notification, a frame may come before) */
    BOOL m_KeyboardStarted;
}

@synthesize ui;

- (instancetype)initWithFrame:(CGRect)frame
{
    self = [super initWithFrame:frame];

    if (self) {
        self.multipleTouchEnabled = YES;
        self.opaque               = YES;
        self.backgroundColor      = [UIColor whiteColor];

        m_Scroller                                = [[UIScrollView alloc] initWithFrame:self.bounds];
        m_Scroller.delegate                       = self;
        m_Scroller.contentSize                    = CGSizeMake(kScrollArea, kScrollArea);
        m_Scroller.showsVerticalScrollIndicator   = NO;
        m_Scroller.showsHorizontalScrollIndicator = NO;
        m_Scroller.scrollsToTop                   = NO;
        m_Scroller.bounces                        = NO;
        /* nidium keeps the axis it chose itself (TouchScroll), what this one would choose may differ */
        m_Scroller.directionalLockEnabled         = NO;
        m_Scroller.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever;
        m_Scroller.userInteractionEnabled         = NO;
        m_Scroller.backgroundColor                = [UIColor clearColor];
        [self addSubview:m_Scroller];

        UIPanGestureRecognizer *pan = m_Scroller.panGestureRecognizer;

        pan.cancelsTouchesInView   = NO;
        pan.delaysTouchesBegan     = NO;
        pan.delaysTouchesEnded     = NO;
        /* The first finger scrolls, as with TouchScroll : two fingers will be a pinch */
        pan.maximumNumberOfTouches = 1;
        [self addGestureRecognizer:pan];

        m_Keys = [[NidiumKeys alloc] initWithView:self];

        /* Displayed from the start : a view that was never displayed isn't animated */
        m_KeyboardTracker                        = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 1, 1)];
        m_KeyboardTracker.userInteractionEnabled = NO;
        m_KeyboardTracker.alpha                  = 0;
        [self addSubview:m_KeyboardTracker];

        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(keyboardWillChange:)
                                                     name:UIKeyboardWillChangeFrameNotification
                                                   object:nil];

        [self recenter];
    }

    return self;
}

- (NidiumKeys *)keys
{
    return m_Keys;
}

- (void)dealloc
{
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    m_Scroller.delegate = nil;
    [self removeGestureRecognizer:m_Scroller.panGestureRecognizer];
    [m_Scroller release];
    [m_Keys stop];
    [m_Keys release];
    [m_KeyboardTracker release];
    [super dealloc];
}

- (void)recenter
{
    CGSize size  = m_Scroller.bounds.size;
    CGPoint half = CGPointMake((kScrollArea - size.width) / 2, (kScrollArea - size.height) / 2);

    /* Before : setting the offset calls scrollViewDidScroll, which must see no move */
    m_ScrollerAt             = half;
    m_Scroller.contentOffset = half;
}

- (void)stopMomentum
{
    if (m_Scroller.decelerating) {
        [m_Scroller setContentOffset:m_Scroller.contentOffset animated:NO];
    }

    m_Momentum = NO;
    [self recenter];
}

- (void)scrollViewWillBeginDragging:(UIScrollView *)scrollView
{
    m_Momentum   = NO;
    m_ScrollerAt = scrollView.contentOffset;
}

- (void)scrollViewDidScroll:(UIScrollView *)scrollView
{
    CGPoint at = scrollView.contentOffset;
    double dx = at.x - m_ScrollerAt.x, dy = at.y - m_ScrollerAt.y;

    m_ScrollerAt = at;

    /* While the finger is down, nidium follows it itself */
    if (!m_Momentum || (dx == 0 && dy == 0) || !self.ui) {
        return;
    }

    UIKitUIInterface *ui = self.ui;

    ui->queueEvent([ui, dx, dy] { ui->fingerMomentum(dx, dy); });
}

- (void)scrollViewDidEndDragging:(UIScrollView *)scrollView willDecelerate:(BOOL)decelerate
{
    if (decelerate) {
        m_Momentum = YES;
    } else {
        [self recenter];
    }
}

- (void)scrollViewDidEndDecelerating:(UIScrollView *)scrollView
{
    UIKitUIInterface *ui = self.ui;

    if (m_Momentum) {
        m_MomentumEndedAt = CACurrentMediaTime();
    }

    if (m_Momentum && ui) {
        ui->queueEvent([ui] { ui->fingerMomentumEnded(); });
    }

    m_Momentum = NO;
    [self recenter];
}

- (BOOL)canBecomeFirstResponder
{
    /* For the keys of a keyboard */
    return YES;
}

- (void)layoutSubviews
{
    [super layoutSubviews];

    if (!CGRectEqualToRect(m_Scroller.frame, self.bounds)) {
        /* A rotation while it goes on : it ends there */
        if (m_Momentum || m_Scroller.decelerating) {
            UIKitUIInterface *ui = self.ui;

            [m_Scroller setContentOffset:m_Scroller.contentOffset animated:NO];

            if (m_Momentum && ui) {
                ui->queueEvent([ui] { ui->fingerMomentumEnded(); });
            }

            m_Momentum = NO;
        }

        m_Scroller.frame = self.bounds;
        [self recenter];
    }

    CGFloat scale = self.window ? self.window.traitCollection.displayScale : 0;

    if (scale > 0) {
        /* MetalContext makes images of this many pixels per point (of the window, which may be scaled down) */
        self.layer.contentsScale = scale * self.transform.a;
    }

    if (self.ui) {
        [self tellSize];
        [self safeAreaInsetsDidChange];
    }
}

/*
    The window of the application is what the keyboard of the screen doesn't cover : it's
    shorter while the keyboard is there, as on Android (and Flutter), so what is laid out at the
    bottom (the field of a chat) is above it, and the display shows the field that has the focus
*/
- (void)tellSize
{
    UIKitUIInterface *ui = self.ui;

    if (ui) {
        CGSize size = self.bounds.size;

        ui->viewResized(static_cast<int>(size.width), static_cast<int>(MAX(size.height - m_Keyboard, 1)));
    }
}

- (void)keyboardWillChange:(NSNotification *)notification
{
    UIWindow *window = self.window;
    NSValue *frame   = notification.userInfo[UIKeyboardFrameEndUserInfoKey];

    if (!window || !frame) {
        return;
    }

    /* The display may be at rest : the window follows the keyboard at each of its ticks */
    if (self.ui) {
        self.ui->wakeDisplay();
    }

    /* Where it will be, in the screen */
    CGRect keyboard = [self convertRect:frame.CGRectValue fromCoordinateSpace:window.screen.coordinateSpace];
    CGRect bounds   = self.bounds;
    CGFloat covered = 0;

    /* Only a keyboard at the bottom covers something : not one that floats (iPad), nor one that left */
    if (CGRectIntersectsRect(keyboard, bounds) && CGRectGetMaxY(keyboard) >= CGRectGetMaxY(bounds) - 1) {
        covered = MAX(CGRectGetMaxY(bounds) - CGRectGetMinY(keyboard), 0);
    }

    UIKitUIInterface *ui         = self.ui;
    NSTimeInterval duration      = [notification.userInfo[UIKeyboardAnimationDurationUserInfoKey] doubleValue];
    UIViewAnimationCurve curve   = static_cast<UIViewAnimationCurve>(
        [notification.userInfo[UIKeyboardAnimationCurveUserInfoKey] integerValue]);
    const bool animated          = ui && ui->getKeyboardResize() == UIInterface::kKeyboardResize_Animated;

    if (!animated || duration <= 0) {
        m_KeyboardMoves = NO;
        [m_KeyboardTracker.layer removeAllAnimations];
        [self keyboardCovers:covered];

        return;
    }

    if (covered == (m_KeyboardMoves ? m_KeyboardTarget : m_Keyboard)) {
        return;
    }

    /* It moves as the keyboard does, from where it is now (it may already move) */
    m_KeyboardFrom    = m_Keyboard;
    m_KeyboardTarget  = covered;
    m_KeyboardMoves   = YES;
    m_KeyboardStarted = YES;

    CGFloat bottom  = CGRectGetMaxY(bounds);
    UIView *tracker = m_KeyboardTracker;
    CALayer *layer  = tracker.layer;

    [UIView performWithoutAnimation:^{
        [layer removeAllAnimations];
        tracker.frame = CGRectMake(0, bottom - m_Keyboard, 1, 1);
    }];

    /*
        The notification comes inside the animation of the keyboard : a change made here is animated
        by it, with its curve (7, which isn't public) and its timing
    */
    tracker.frame = CGRectMake(0, bottom - covered, 1, 1);

    if (layer.animationKeys.count == 0) {
        /* Not inside it : the same duration and curve (the old API takes the curve as it is) */
        [UIView performWithoutAnimation:^{
            tracker.frame = CGRectMake(0, bottom - m_Keyboard, 1, 1);
        }];
        [UIView beginAnimations:nil context:NULL];
        [UIView setAnimationDuration:duration];
        [UIView setAnimationCurve:curve];
        tracker.frame = CGRectMake(0, bottom - covered, 1, 1);
        [UIView commitAnimations];
    }

    /*
        What is read at a tick of the display is on the screen a frame or two later, the keyboard is
        where it should be at that time : the tracker is ahead by two frames
    */
    NSInteger fps       = window.screen.maximumFramesPerSecond;
    CFTimeInterval lead = 2.0 / (fps > 0 ? fps : 60);

    for (NSString *key in layer.animationKeys) {
        CAAnimation *animation = [[[layer animationForKey:key] copy] autorelease];
        CFTimeInterval begins  = animation.beginTime > 0 ? [layer convertTime:animation.beginTime toLayer:nil]
                                                         : CACurrentMediaTime();

        animation.beginTime = [layer convertTime:begins - lead fromLayer:nil];
        [layer addAnimation:animation forKey:key];
    }
}

- (BOOL)keyboardMoves
{
    return m_KeyboardMoves;
}

- (void)keyboardCovers:(CGFloat)covered
{
    if (covered != m_Keyboard) {
        m_Keyboard = covered;
        [self tellSize];
        [self safeAreaInsetsDidChange];
    }
}

- (void)keyboardStep
{
    if (!m_KeyboardMoves || !m_KeyboardStarted) {
        return;
    }

    CALayer *now = m_KeyboardTracker.layer.presentationLayer;

    if (!now || m_KeyboardTracker.layer.animationKeys.count == 0) {
        /* It's where it goes */
        m_KeyboardMoves = NO;
        [self keyboardCovers:m_KeyboardTarget];

        return;
    }

    /* In whole points : the window has a size in points */
    CGFloat covered = round(CGRectGetMaxY(self.bounds) - CGRectGetMinY(now.frame));

    if (covered < MIN(m_KeyboardFrom, m_KeyboardTarget) || covered > MAX(m_KeyboardFrom, m_KeyboardTarget)) {
        /* Not on its way yet (the first frame of the animation may not be there) */
        return;
    }

    [self keyboardCovers:covered];
}

/*
    What the status bar, the island and the indicator of home cover : env(safe-area-inset-*). The
    bottom isn't what the keyboard covers (the window ends above it)
*/
- (void)safeAreaInsetsDidChange
{
    [super safeAreaInsetsDidChange];

    UIKitUIInterface *ui = self.ui;
    UIEdgeInsets insets  = self.safeAreaInsets;

    if (ui) {
        float top = insets.top, right = insets.right, left = insets.left;
        float bottom = static_cast<float>(MAX(insets.bottom - m_Keyboard, 0));

        ui->queueEvent([ui, top, right, bottom, left] { ui->setSafeArea(top, right, bottom, left); });
    }
}

/*
    The first finger is also a mouse, as SDL makes one on the other platforms :
    it moves where the finger is and presses when it comes down, before the
    finger itself is told (TouchScroll::passes() relies on this order). The
    others are fingers only. A touch the system takes (its own gesture, a call)
    is cancelled : nothing is clicked, nothing goes on.
*/
- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    UIKitUIInterface *ui = self.ui;

    if (!ui) {
        return;
    }

    /*
        A finger on what still goes on stops it, and presses nothing, as in any list of the system.
        Said here, before the press : the scroll view stops by itself when the finger comes down, and
        may say that its momentum ended before (scrollViewDidEndDecelerating), and what moved slowly a
        moment ago is still moving for the eye.
    */
    if (m_Momentum || m_Scroller.decelerating || CACurrentMediaTime() - m_MomentumEndedAt < kCaughtAfter) {
        [m_Scroller setContentOffset:m_Scroller.contentOffset animated:NO];
        m_Momentum = NO;

        if (!m_Primary) {
            ui->queueEvent([ui] { ui->fingerCaught(); });
        }
    }

    for (UITouch *touch in touches) {
        CGPoint at  = [touch locationInView:self];
        uint64_t id = reinterpret_cast<uintptr_t>(touch);
        float x = at.x, y = at.y;

        if (!m_Primary) {
            int clicks  = static_cast<int>(touch.tapCount);
            m_Primary   = touch;
            m_PrimaryAt = CGPointMake(lround(at.x), lround(at.y));

            ui->queueEvent([ui, x, y, clicks] {
                ui->mouseMoved(x, y, 0, 0, true);
                ui->mouseButton(x, y, true, 1, clicks > 0 ? clicks : 1, true);
            });
        }

        ui->queueEvent([ui, id, x, y] { ui->finger(TouchScroll::kDown, id, x, y); });
    }
}

- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    UIKitUIInterface *ui = self.ui;

    if (!ui) {
        return;
    }

    for (UITouch *touch in touches) {
        CGPoint at  = [touch locationInView:self];
        uint64_t id = reinterpret_cast<uintptr_t>(touch);
        float x = at.x, y = at.y;

        if (touch == m_Primary) {
            /* In whole points, as the mouse is told : a slow move adds up instead of being 0 each time */
            CGPoint whole = CGPointMake(lround(at.x), lround(at.y));
            int dx = static_cast<int>(whole.x - m_PrimaryAt.x), dy = static_cast<int>(whole.y - m_PrimaryAt.y);

            m_PrimaryAt = whole;

            ui->queueEvent([ui, x, y, dx, dy] { ui->mouseMoved(x, y, dx, dy, true); });
        }

        ui->queueEvent([ui, id, x, y] { ui->finger(TouchScroll::kMotion, id, x, y); });
    }
}

- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    [self touches:touches leftCancelled:NO];
}

- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event
{
    [self touches:touches leftCancelled:YES];
}

- (void)touches:(NSSet<UITouch *> *)touches leftCancelled:(BOOL)cancelled
{
    UIKitUIInterface *ui = self.ui;

    for (UITouch *touch in touches) {
        CGPoint at  = [touch locationInView:self];
        uint64_t id = reinterpret_cast<uintptr_t>(touch);
        float x = at.x, y = at.y;
        int phase = cancelled ? TouchScroll::kCancel : TouchScroll::kUp;

        if (touch == m_Primary) {
            int clicks = static_cast<int>(touch.tapCount);
            m_Primary  = nil;

            if (ui && cancelled) {
                ui->queueEvent([ui, x, y] { ui->mouseCancelled(x, y, true); });
            } else if (ui) {
                ui->queueEvent([ui, x, y, clicks] { ui->mouseButton(x, y, false, 1, clicks > 0 ? clicks : 1, true); });
            }
        }

        if (ui) {
            ui->queueEvent([ui, id, x, y, phase] { ui->finger(phase, id, x, y); });
        }
    }
}

- (void)pressesBegan:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)event
{
    NSSet<UIPress *> *others = [m_Keys began:presses inField:NO composing:NO];

    if (others.count > 0) {
        [super pressesBegan:others withEvent:event];
    }
}

- (void)pressesEnded:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)event
{
    NSSet<UIPress *> *others = [m_Keys ended:presses inField:NO];

    if (others.count > 0) {
        [super pressesEnded:others withEvent:event];
    }
}

- (void)pressesCancelled:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)event
{
    NSSet<UIPress *> *others = [m_Keys ended:presses inField:NO];

    if (others.count > 0) {
        [super pressesCancelled:others withEvent:event];
    }
}

@end
// }}}

// {{{ NidiumContainer
@implementation NidiumContainer
{
    NidiumView *m_View;
}

@synthesize fitSize;

- (instancetype)initWithFrame:(CGRect)frame
{
    self = [super initWithFrame:frame];

    if (self) {
        self.backgroundColor = [UIColor blackColor];
        m_View               = [[NidiumView alloc] initWithFrame:self.bounds];
        [self addSubview:m_View];
    }

    return self;
}

- (void)dealloc
{
    [m_View release];
    [super dealloc];
}

- (NidiumView *)nidiumView
{
    return m_View;
}

- (CGFloat)scaleFor:(CGSize)size
{
    CGSize fit = self.fitSize;

    if (fit.width <= 0 || fit.height <= 0 || size.width <= 0 || size.height <= 0) {
        return 1;
    }

    return MIN(1, MIN(size.width / fit.width, size.height / fit.height));
}

- (void)setFitSize:(CGSize)size
{
    fitSize = size;
    [self setNeedsLayout];
}

- (void)layoutSubviews
{
    [super layoutSubviews];

    CGSize size   = self.bounds.size;
    CGFloat scale = [self scaleFor:size];
    CGRect inside = CGRectMake(0, 0, size.width / scale, size.height / scale);

    if (!CGRectEqualToRect(m_View.bounds, inside) || m_View.transform.a != scale) {
        m_View.transform = CGAffineTransformIdentity;
        m_View.bounds    = inside;
        m_View.center    = CGPointMake(CGRectGetMidX(self.bounds), CGRectGetMidY(self.bounds));
        m_View.transform = CGAffineTransformMakeScale(scale, scale);
        [m_View setNeedsLayout];
    }
}

/* The keys of a keyboard go to the view */
- (BOOL)canBecomeFirstResponder
{
    return NO;
}
@end
// }}}
