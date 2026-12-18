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

@implementation NidiumView
{
    /* The touch that is a mouse for the application (the first one), and where it was */
    UITouch *m_Primary;
    CGPoint m_PrimaryAt;
    UIScrollView *m_Scroller;
    /* Where it was when it was last told, and whether it decelerates after a finger */
    CGPoint m_ScrollerAt;
    BOOL m_Momentum;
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

        [self recenter];
    }

    return self;
}

- (void)dealloc
{
    m_Scroller.delegate = nil;
    [self removeGestureRecognizer:m_Scroller.panGestureRecognizer];
    [m_Scroller release];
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
        /* MetalContext makes images of this many pixels per point */
        self.layer.contentsScale = scale;
    }

    if (self.ui) {
        self.ui->viewResized(static_cast<int>(self.bounds.size.width), static_cast<int>(self.bounds.size.height));
        [self safeAreaInsetsDidChange];
    }
}

/* What the status bar, the island and the indicator of home cover : env(safe-area-inset-*) */
- (void)safeAreaInsetsDidChange
{
    [super safeAreaInsetsDidChange];

    UIKitUIInterface *ui = self.ui;
    UIEdgeInsets insets  = self.safeAreaInsets;

    if (ui) {
        float top = insets.top, right = insets.right, bottom = insets.bottom, left = insets.left;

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

    /* A finger on what still goes on stops it (TouchScroll also makes it press nothing) */
    if (m_Momentum || m_Scroller.decelerating) {
        [m_Scroller setContentOffset:m_Scroller.contentOffset animated:NO];
        m_Momentum = NO;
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

/*
    The keys of a keyboard (an iPad's, the Mac's in the simulator). What a key types
    comes with its press until the field is a UITextInput : UIKit doesn't repeat a key
    that is held, nor compose (dead keys, input methods) this way.
*/
- (void)pressesBegan:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)event
{
    UIKitUIInterface *ui = self.ui;
    BOOL handled         = NO;

    for (UIPress *press in presses) {
        UIKey *key = press.key;

        if (!key || !ui) {
            continue;
        }

        int location = 0;
        int code     = KeyCode(key, &location);
        int mods     = KeyModifiers(key.modifierFlags, code);

        ui->queueEvent([ui, code, location, mods] { ui->keyEvent(code, location, mods, false, false); });

        /*
            What it types, without a shortcut (command, control). The keys that type nothing have
            a name instead ("UIKeyInputUpArrow", "UIKeyInputEscape"...), or a character of the
            private use of AppKit
        */
        NSString *typed = key.characters;

        if (typed.length > 0 && ![typed hasPrefix:@"UIKeyInput"]
            && !(key.modifierFlags & (UIKeyModifierCommand | UIKeyModifierControl))) {
            unichar first = [typed characterAtIndex:0];

            if (first >= 32 && first != 127 && !(first >= 0xF700 && first <= 0xF8FF)) {
                std::string text = typed.UTF8String;

                ui->queueEvent([ui, text] { ui->textInput(text.c_str()); });
            }
        }

        handled = YES;
    }

    if (!handled) {
        [super pressesBegan:presses withEvent:event];
    }
}

- (void)pressesEnded:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)event
{
    UIKitUIInterface *ui = self.ui;
    BOOL handled         = NO;

    for (UIPress *press in presses) {
        UIKey *key = press.key;

        if (!key || !ui) {
            continue;
        }

        int location = 0;
        int code     = KeyCode(key, &location);
        int mods     = KeyModifiers(key.modifierFlags, code);

        ui->queueEvent([ui, code, location, mods] { ui->keyEvent(code, location, mods, false, true); });

        handled = YES;
    }

    if (!handled) {
        [super pressesEnded:presses withEvent:event];
    }
}

- (void)pressesCancelled:(NSSet<UIPress *> *)presses withEvent:(UIPressesEvent *)event
{
    [self pressesEnded:presses withEvent:event];
}

@end
// }}}
