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
    void release();
    void stopMomentum();
    void send(double dx, double dy, int state, int flags);

    UIInterface *m_UI;
    State m_State = kIdle;
    uint64_t m_Finger = 0;
    /* Where the finger came down (what the gesture is about), and where it was last */
    double m_StartX = 0, m_StartY = 0;
    double m_LastX = 0, m_LastY = 0;
    /* The axis the gesture scrolls along, chosen when it starts */
    bool m_Vertical = true;
    /* The gestures that had been given what they scroll when this one was started, and the frames that had run */
    uint64_t m_AskedAt    = 0;
    uint64_t m_AskedFrame = 0;
    /* The mouse events of the finger that is down aren't for the application */
    bool m_Swallow = false;
    /* Where the finger was lately : how fast it went when it left */
    std::deque<Sample> m_Samples;

    /* What goes on once the finger left : points a second, along the axis */
    bool m_Momentum       = false;
    double m_Velocity     = 0;
    uint64_t m_MomentumAt = 0;
};

} // namespace Interface
} // namespace Nidium

#endif
