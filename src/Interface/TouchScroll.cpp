/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Interface/TouchScroll.h"

#include <math.h>

#include "Binding/JSWindow.h"
#include "Core/Utils.h"
#include "Frontend/Context.h"
#include "Frontend/InputHandler.h"
#include "Graphics/CanvasHandler.h"
#include "Interface/UIInterface.h"

using Nidium::Frontend::InputEvent;

namespace Nidium {
namespace Interface {

namespace {
/* How far a finger goes, in points, before it's more than a press */
const double kSlop = 10;
/* How fast it has to leave, in points a second, for what it scrolled to go on ; and the most it's believed */
const double kMinFling = 80, kMaxFling = 8000;
/* What is left of the speed after a millisecond (what UIScrollView has), and the speed it ends at */
const double kFriction = 0.998, kMinSpeed = 25;
/* The speed is the one of the last moments, in ns : a finger that stopped before it left throws nothing */
const uint64_t kVelocityWindow = 100 * 1000000ULL, kStillFor = 60 * 1000000ULL;
/* The left button, for SDL */
const int kButton = 1;
} // namespace

/*
    What scrolls, and no wheel : a finger isn't one (the web has no "wheel"
    event for it either), and a wheel says where a pointer is, which hovers
    what is under it while a finger that left is nowhere
*/
void TouchScroll::send(double dx, double dy, int state, int flags)
{
    m_UI->scrollWheel(static_cast<int>(m_StartX), static_cast<int>(m_StartY), dx, dy, state, flags, false);
}

bool TouchScroll::passes(Mouse what)
{
    if (what == kPress) {
        /* A finger on what still moves stops it, and that's all it does */
        m_Swallow = m_Momentum || m_Caught;
        m_Caught  = false;

        if (m_Swallow && !m_Momentum) {
            return false;
        }

        if (m_Momentum) {
            this->stopMomentum();
            return false;
        }

        return true;
    }

    /* SDL moves the mouse to a finger before it presses : one that comes down on what still moves isn't a pointer */
    if (what == kMove && m_Momentum) {
        return false;
    }

    if (!m_Swallow) {
        return true;
    }

    if (what == kRelease) {
        m_Swallow = false;
    }

    return false;
}

void TouchScroll::finger(Finger what, uint64_t id, double x, double y)
{
    uint64_t now = Core::Utils::GetTick();

    if (what == kDown) {
        if (m_State != kIdle) {
            /* Another finger */
            return;
        }

        m_AwaitMomentum = false;

        /* SDL sends the press before the finger : m_Swallow says it was on what moved */
        if (m_Momentum) {
            this->stopMomentum();
            m_Swallow = true;
        }

        m_State  = m_Swallow ? kCaught : kPressed;
        m_Finger = id;
        m_Pan    = kPan_Both;
        m_StartX = m_LastX = x;
        m_StartY = m_LastY = y;
        m_Samples.clear();
        m_Samples.push_back({ now, x, y });

        return;
    }

    if (m_State == kIdle || id != m_Finger) {
        return;
    }

    m_Samples.push_back({ now, x, y });

    while (m_Samples.size() > 2 && now - m_Samples.front().time > kVelocityWindow) {
        m_Samples.pop_front();
    }

    if (what == kUp || what == kCancel) {
        this->release(what == kCancel);
        return;
    }

    switch (m_State) {
        case kPressed:
        case kCaught:
            if (fabs(x - m_StartX) > kSlop || fabs(y - m_StartY) > kSlop) {
                this->begin(x, y);
            }
            break;
        case kDeciding:
            this->decide();

            if (m_State == kScrolling) {
                this->scrollTo(x, y);
            }
            break;
        case kScrolling:
            this->scrollTo(x, y);
            break;
        default:
            break;
    }
}

/*
    The gesture starts, with how far the finger went : what it finds under the
    finger that scrolls that way is what the frame latches, if anything
*/
void TouchScroll::begin(double x, double y)
{
    Frontend::Context *ctx = m_UI->getNidiumContext();

    if (!ctx) {
        return;
    }

    m_Vertical = fabs(y - m_StartY) >= fabs(x - m_StartX);

    /* Along an axis the application doesn't let scroll (touch-action) : the gesture is its own */
    if ((m_Vertical && m_Pan == kPan_Horizontal)
        || (!m_Vertical && m_Pan == kPan_Vertical)) {
        m_State = kDragging;
        return;
    }

    ctx->getInputHandler()->setCurrentScrollHandler(nullptr);
    this->send(m_Vertical ? 0 : m_StartX - x, m_Vertical ? m_StartY - y : 0, InputEvent::kScrollState_start,
               InputEvent::kScrollFlag_Gesture);

    m_AskedAt    = ctx->getInputHandler()->getScrollGestures();
    m_AskedFrame = ctx->getFrameCount();
    m_LastX      = x;
    m_LastY   = y;
    m_State   = kDeciding;
}

void TouchScroll::decide()
{
    Frontend::Context *ctx = m_UI->getNidiumContext();

    if (!ctx) {
        m_State = kDragging;
        return;
    }

    bool answered = ctx->getInputHandler()->getScrollGestures() != m_AskedAt;

    /* An event is given to the canvases by the second frame that follows : later than that, nothing took it */
    if (!answered && ctx->getFrameCount() < m_AskedFrame + 4) {
        return;
    }

    if (!answered || !ctx->getInputHandler()->getCurrentScrollHandler()) {
        m_State = kDragging;
        return;
    }

    m_State = kScrolling;

    if (!m_Swallow) {
        /* What the finger pressed isn't clicked : it's let go, where it was pressed */
        Binding::JSWindow *window = Binding::JSWindow::GetObject(ctx->getNJS());

        if (window) {
            window->mouseClick(static_cast<int>(m_StartX), static_cast<int>(m_StartY), 0, kButton, 1,
                               Binding::JSWindow::kMouse_Cancelled | Binding::JSWindow::kMouse_Touch);
        }

        m_Swallow = true;
    }
}

void TouchScroll::scrollTo(double x, double y)
{
    double dx = m_Vertical ? 0 : m_LastX - x, dy = m_Vertical ? m_LastY - y : 0;

    m_LastX = x;
    m_LastY = y;

    if (dx != 0 || dy != 0) {
        this->send(dx, dy, InputEvent::kScrollState_move, InputEvent::kScrollFlag_Gesture);
    }
}

void TouchScroll::release(bool cancelled)
{
    State state = m_State;

    m_State = kIdle;

    if (state == kDeciding) {
        this->decide();
        state = m_State;
        m_State = kIdle;
    }

    if (state != kScrolling && state != kDeciding) {
        /* A drag, or a press : what the system would make go on is nothing */
        if (m_SystemMomentum) {
            m_UI->stopSystemMomentum();
        }
        return;
    }

    this->send(0, 0, InputEvent::kScrollState_end, InputEvent::kScrollFlag_Gesture);

    if (m_SystemMomentum) {
        /* What the system says next (momentum()) is what goes on */
        m_AwaitMomentum = state == kScrolling && !cancelled;

        if (!m_AwaitMomentum) {
            m_UI->stopSystemMomentum();
        }
        return;
    }

    if (state != kScrolling || cancelled || m_Samples.size() < 2) {
        return;
    }

    /* How fast the finger went in its last moments, unless it had stopped */
    const Sample &first = m_Samples.front(), &last = m_Samples.back();
    const Sample &before = m_Samples[m_Samples.size() - 2];
    double seconds = (last.time - first.time) / 1e9;

    if (seconds < 0.005 || last.time - before.time > kStillFor) {
        return;
    }

    double velocity = (m_Vertical ? first.y - last.y : first.x - last.x) / seconds;

    if (fabs(velocity) < kMinFling) {
        return;
    }

    m_Velocity   = nidium_clamp(velocity, -kMaxFling, kMaxFling);
    m_Momentum   = true;
    m_MomentumAt = last.time;
}

void TouchScroll::stopMomentum()
{
    m_AwaitMomentum = false;

    if (!m_Momentum) {
        return;
    }

    m_Momentum = false;
    this->send(0, 0, InputEvent::kScrollState_end,
               InputEvent::kScrollFlag_Gesture | InputEvent::kScrollFlag_Momentum);

    if (m_SystemMomentum) {
        /* The end of what scrolls, or a finger came down : the system stops too */
        m_UI->stopSystemMomentum();
    }
}

void TouchScroll::momentum(double dx, double dy)
{
    if (!m_AwaitMomentum && !m_Momentum) {
        return;
    }

    Frontend::Context *ctx = m_UI->getNidiumContext();

    if (!ctx) {
        return;
    }

    m_AwaitMomentum = false;
    m_Momentum      = true;

    Graphics::CanvasHandler *target = ctx->getInputHandler()->getCurrentScrollHandler();

    /* Along the axis of the gesture */
    dx = m_Vertical ? 0 : dx;
    dy = m_Vertical ? dy : 0;

    if (!target || !target->canScrollBy(dx, dy)) {
        this->stopMomentum();
        return;
    }

    if (dx != 0 || dy != 0) {
        this->send(dx, dy, InputEvent::kScrollState_move,
                   InputEvent::kScrollFlag_Gesture | InputEvent::kScrollFlag_Momentum);
    }
}

void TouchScroll::momentumEnded()
{
    m_AwaitMomentum = false;

    if (!m_Momentum) {
        return;
    }

    m_Momentum = false;
    this->send(0, 0, InputEvent::kScrollState_end,
               InputEvent::kScrollFlag_Gesture | InputEvent::kScrollFlag_Momentum);
}

void TouchScroll::tick()
{
    if (m_State == kDeciding) {
        this->decide();
    }

    /* The system's goes on by itself */
    if (!m_Momentum || m_SystemMomentum) {
        return;
    }

    Frontend::Context *ctx = m_UI->getNidiumContext();
    uint64_t now           = Core::Utils::GetTick();
    double ms              = (now - m_MomentumAt) / 1e6;

    if (!ctx || ms < 1) {
        return;
    }

    m_MomentumAt = now;

    /* The distance of a speed that fades : its integral over this time */
    double left     = pow(kFriction, ms);
    double distance = m_Velocity * (left - 1) / log(kFriction) / 1000;

    m_Velocity *= left;

    Graphics::CanvasHandler *target = ctx->getInputHandler()->getCurrentScrollHandler();
    double dx = m_Vertical ? 0 : distance, dy = m_Vertical ? distance : 0;

    /* It ends when it's slow, and at the end of what it scrolls */
    if (fabs(m_Velocity) < kMinSpeed || !target || !target->canScrollBy(dx, dy)) {
        this->stopMomentum();
        return;
    }

    this->send(dx, dy, InputEvent::kScrollState_move,
               InputEvent::kScrollFlag_Gesture | InputEvent::kScrollFlag_Momentum);
}

} // namespace Interface
} // namespace Nidium
