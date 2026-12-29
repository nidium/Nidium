/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/ScrollBounce.h"

#include <algorithm>
#include <cmath>

#include "Core/Utils.h"
#include "Frontend/Context.h"
#include "Frontend/InputHandler.h"
#include "Graphics/CanvasHandler.h"
#include "Interface/SystemInterface.h"

using Nidium::Frontend::InputEvent;

namespace Nidium {
namespace Graphics {

/* What it follows of the fingers at first, as the scroll views of iOS. It never goes further than the size of what is seen. */
static constexpr double kFollows = 0.55;
/* The spring has no oscillation : its frequency (a second), and when it's over (points, points a second) */
static constexpr double kSpring = 12, kNear = 0.25, kSlow = 5;
/* The fastest it starts at : it goes about 0.03 times that far */
static constexpr double kFastest = 4000;
/* The time between two events of a momentum, when what is measured can't be (ms) : several can come at once */
static constexpr double kShortest = 6, kLongest = 34;

static double Resisted(double pulled, double size)
{
    return size > 0 ? std::copysign((1 - 1 / (std::fabs(pulled) * kFollows / size + 1)) * size, pulled) : 0;
}

/* The contrary : how far the fingers would be for it to be shown there */
static double PulledFor(double shown, double size)
{
    const double part = size > 0 ? std::min(std::fabs(shown) / size, 0.99) : 0;

    return std::copysign((1 / (1 - part) - 1) * size / kFollows, shown);
}

double ScrollBounce::pull(double by, double size)
{
    if (!m_Held) {
        /* Caught where it is */
        m_Held   = true;
        m_Pulled = PulledFor(m_Shown, size);
    }

    const double before = m_Pulled;

    m_Pulled += by;

    if (before != 0 && std::signbit(before) != std::signbit(m_Pulled)) {
        const double left = m_Pulled;

        m_Pulled = m_Shown = 0;

        return left;
    }

    m_Shown = Resisted(m_Pulled, size);

    return 0;
}

void ScrollBounce::release(double velocity, uint64_t now)
{
    m_Held     = false;
    m_From     = m_Shown;
    m_Velocity = std::clamp(velocity, -kFastest, kFastest);
    m_Start    = now;
}

bool ScrollBounce::step(uint64_t now)
{
    if (m_Held) {
        return true;
    }

    /* Critically damped */
    const double time = now > m_Start ? (now - m_Start) / 1e9 : 0;
    const double rise = m_Velocity + kSpring * m_From, fade = std::exp(-kSpring * time);

    m_Shown = (m_From + rise * time) * fade;

    const double speed = (rise - kSpring * (m_From + rise * time)) * fade;

    if (std::fabs(m_Shown) < kNear && std::fabs(speed) < kSlow) {
        m_Shown = 0;

        return false;
    }

    return true;
}

// {{{ CanvasHandler
bool CanvasHandler::bounces(bool vertical) const
{
    return m_Overscroll[vertical] != kOverscroll_None && !m_AllowNegativeScroll
           && (vertical ? m_ScrollableY : m_ScrollableX) && this->getScrollRange(vertical) > 0;
}

double CanvasHandler::shownScroll(bool vertical) const
{
    double position = vertical ? m_Content.scrollTop : m_Content.scrollLeft;

    if (m_Bounce && m_Bounce->isVertical() == vertical) {
        position += m_Bounce->shown();
    }

    if (position == 0) {
        /* Nearly all of them, twice at each frame */
        return 0;
    }

    const double ratio
        = Interface::SystemInterface::GetInstance()->backingStorePixelRatio();

    /* (a script can put it anywhere) */
    return std::round(position * ratio) / ratio;
}

double CanvasHandler::getBounce(bool vertical) const
{
    return this->shownScroll(vertical) - (vertical ? m_Content.scrollTop : m_Content.scrollLeft);
}

void CanvasHandler::stopBounce()
{
    if (!m_Bounce) {
        return;
    }

    m_Bounce.reset();
    m_NidiumContext->bouncing(this, false);

    this->touched();

    if (m_Overflow) {
        this->spilled();
    }
}

void CanvasHandler::bounceMoved()
{
    this->touched();

    if (m_Overflow) {
        /* What a canvas that doesn't clip has goes out of it */
        this->spilled();
    }
}

void CanvasHandler::releaseBounce()
{
    if (this->isBounceHeld()) {
        m_Bounce->release(0, Core::Utils::GetTick());
        m_NidiumContext->requestFrame();
    }
}

bool CanvasHandler::stepBounce(uint64_t now)
{
    const bool goes = m_Bounce && m_Bounce->step(now);

    this->bounceMoved();

    if (!goes) {
        m_Bounce.reset();
    }

    return goes;
}

void CanvasHandler::scrollByGesture(const InputEvent *ev)
{
    const bool momentum = (ev->m_data[6] & InputEvent::kScrollFlag_Momentum) != 0;
    const uint64_t now  = Core::Utils::GetTick();
    const double since  = (now - m_LastGesture) / 1e6;

    m_LastGesture = now;

    if (!momentum) {
        m_MomentumSpent = false;
    } else if (m_Bounce || m_MomentumSpent) {
        /* The spring has it, and what is left of the momentum is for nothing : it can last longer than the spring */
        m_MomentumSpent = true;
        return;
    }

    if (ev->m_ScrollX == 0 && ev->m_ScrollY == 0) {
        return;
    }

    const bool vertical = std::fabs(ev->m_ScrollY) >= std::fabs(ev->m_ScrollX);
    double by           = vertical ? ev->m_ScrollY : ev->m_ScrollX;
    const float extent  = vertical ? this->getComputedHeight() : this->getComputedWidth();
    const double size   = std::isnan(extent) ? 0 : extent;

    if (m_Bounce) {
        if (m_Bounce->isVertical() != vertical) {
            /* Along the other axis : the fingers aren't straight */
            return;
        }

        by = m_Bounce->pull(by, size);
        this->bounceMoved();
        m_NidiumContext->requestFrame();

        if (m_Bounce->shown() == 0) {
            this->stopBounce();
        }

        if (by == 0) {
            return;
        }
    }

    const double range = this->getScrollRange(vertical);
    const double to    = (vertical ? m_Content.scrollTop : m_Content.scrollLeft) + by;
    /* (a script can have scrolled it further than its end) */
    const double over = by < 0 ? std::max(std::min(to, 0.), by) : std::min(std::max(to - range, 0.), by);

    this->scroll(vertical ? 0 : by, vertical ? by : 0);

    if (over == 0 || !this->bounces(vertical)) {
        return;
    }

    m_Bounce = std::make_unique<ScrollBounce>(vertical);

    if (momentum) {
        m_MomentumSpent = true;
        m_Bounce->release(by * 1000 / std::clamp(since, kShortest, kLongest), now);
    } else {
        m_Bounce->pull(over, size);
    }

    this->bounceMoved();
    m_NidiumContext->bouncing(this, true);
}
// }}}

} // namespace Graphics
} // namespace Nidium
