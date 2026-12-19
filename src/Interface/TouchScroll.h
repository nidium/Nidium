/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_touchscroll_h__
#define interface_touchscroll_h__

#include <stdint.h>

#include <deque>

namespace Nidium {
namespace Interface {

class UIInterface;

/*
    What a finger on a touch screen does, where the system only says where
    the fingers are (Linux) : a finger that moves over something that scrolls
    scrolls it, as a trackpad does on macOS, and what it scrolled goes on by
    itself for a while once the finger left.

    SDL makes mouse events of the first finger : a press when it comes down, a
    release when it leaves. They are what an application sees of a touch, so
    that what is pressed and what is dragged work as with a mouse. Once the
    finger has moved a little, the frame says whether something scrolls that
    way under it (the gesture is started to ask, CanvasHandler::handleScroll()) :
    - nothing does : it's a drag, the mouse events go on ;
    - something does : the press is cancelled (a release that makes no click,
      JSWindow::mouseClick()), the mouse events of this finger stop, and the
      finger scrolls. The events are the ones of a gesture
      (InputEvent::kScrollFlag_Gesture), then of its momentum. They aren't
      the ones of a wheel : nothing says where a pointer is, there is none.
    A finger that comes down while it still goes stops it, and presses nothing.

    Only the first finger counts. Positions are points of the window.
*/
class TouchScroll
{
public:
    enum Finger {
        kDown,
        kMotion,
        kUp,
        /* The system took the finger (a gesture of its own, a call) : what it scrolled doesn't go on */
        kCancel,
    };

    enum Mouse {
        kPress,
        kMove,
        kRelease,
    };

    explicit TouchScroll(UIInterface *ui) : m_UI(ui)
    {
    }

    /* A finger of a touch screen (not of a trackpad) */
    void finger(Finger what, uint64_t id, double x, double y);

    /* A mouse event SDL made of a finger : false when the application mustn't get it */
    bool passes(Mouse what);

    /* At each turn of the loop : what goes on without a finger */
    void tick();
    /* tick() has something to do : what it scrolls goes on (computed here), or it decides */
    bool busy() const
    {
        return m_State == kDeciding || (m_Momentum && !m_SystemMomentum);
    }

    /*
        Where the system scrolls by itself once the finger left (iOS : a UIScrollView whose
        gesture is the one of the finger, which decelerates as every list of the system), what
        goes on is what it says instead of what is computed here : how much it moved along the
        axis of the gesture since the last time (momentum()), and when it stopped
        (momentumEnded()). Whether the finger scrolls or drags is still decided here.
    */
    void setSystemMomentum(bool system)
    {
        m_SystemMomentum = system;
    }
    void momentum(double dx, double dy);
    void momentumEnded();
    /*
        The finger that comes next came down on what moved by itself, as the system saw it (its
        momentum may have been told as ended before the finger) : it stops it, and presses nothing
    */
    void caught()
    {
        m_Caught = true;
    }
    /*
        The application keeps finger |id| (preventDefault() of its touchstart or touchmove, touch-action) :
        it scrolls nothing, unless it already does
    */
    void hold(uint64_t id)
    {
        if (m_State != kIdle && m_Finger == id && m_State != kScrolling) {
            m_State = kDragging;
        }
    }
    /*
        What finger |id| may scroll (touch-action: pan-x, pan-y) : a gesture along the other axis is the
        application's (a drag), as a kept finger is. Told when it comes down.
    */
    enum Pan { kPan_Both, kPan_Horizontal, kPan_Vertical };
    void pan(uint64_t id, Pan pan)
    {
        if (m_Finger == id) {
            m_Pan = pan;
        }
    }

private:
    enum State {
        kIdle,
        /* Down, and not far from where it came down */
        kPressed,
        /* Down on what was still moving : it pressed nothing */
        kCaught,
        /* The gesture was started, the frame hasn't said yet whether it scrolls something */
        kDeciding,
        kDragging,
        kScrolling,
    };

    struct Sample
    {
        uint64_t time;
        double x, y;
    };

    void begin(double x, double y);
    void decide();
    void scrollTo(double x, double y);
    void release(bool cancelled = false);
    void stopMomentum();
    void send(double dx, double dy, int state, int flags);

    UIInterface *m_UI;
    State m_State = kIdle;
    uint64_t m_Finger = 0;
    /* Where the finger came down (what the gesture is about), and where it was last */
    double m_StartX = 0, m_StartY = 0;
    double m_LastX = 0, m_LastY = 0;
    /* The axis the gesture scrolls along, chosen when it starts, and the ones the application lets it */
    bool m_Vertical = true;
    Pan m_Pan       = kPan_Both;
    /* The gestures that had been given what they scroll when this one was started, and the frames that had run */
    uint64_t m_AskedAt    = 0;
    uint64_t m_AskedFrame = 0;
    /* The mouse events of the finger that is down aren't for the application */
    bool m_Swallow = false;
    /* caught() : the next press is on what moved */
    bool m_Caught = false;
    /* Where the finger was lately : how fast it went when it left */
    std::deque<Sample> m_Samples;

    /* The momentum comes from the system (setSystemMomentum()), the finger left what it scrolled */
    bool m_SystemMomentum = false;
    bool m_AwaitMomentum  = false;

    /* What goes on once the finger left : points a second, along the axis */
    bool m_Momentum       = false;
    double m_Velocity     = 0;
    uint64_t m_MomentumAt = 0;
};

} // namespace Interface
} // namespace Nidium

#endif
