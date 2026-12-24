/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_scrollbounce_h__
#define graphics_scrollbounce_h__

#include <stdint.h>

namespace Nidium {
namespace Graphics {

/*
    How far what a canvas scrolls is shown past its end, along one axis : the system says it nowhere, its scroll views do it
    themselves. The position of the canvas isn't touched, it stays at its end : this is only added to where its children are.

    - The fingers pull it : it follows them less and less.
    - Once they left, or when the momentum gets to the end with some speed, a spring brings it back.

    Distances are in points, positive past the end and negative before the start.
*/
class ScrollBounce
{
public:
    explicit ScrollBounce(bool vertical) : m_Vertical(vertical)
    {
    }

    bool isVertical() const
    {
        return m_Vertical;
    }

    /* The fingers hold it */
    bool isHeld() const
    {
        return m_Held;
    }

    double shown() const
    {
        return m_Shown;
    }

    /* The fingers go |by| further, in what shows |size|. Returns what is left to scroll once it's back at the end. */
    double pull(double by, double size);
    /* It goes back from where it is, starting at |velocity| (points a second) */
    void release(double velocity, uint64_t now);
    /* False once it's back */
    bool step(uint64_t now);

private:
    bool m_Vertical;
    bool m_Held    = false;
    double m_Shown = 0;
    /* How far the fingers went */
    double m_Pulled = 0;
    /* The spring : where and when it started, and how fast */
    double m_From = 0, m_Velocity = 0;
    uint64_t m_Start = 0;
};

} // namespace Graphics
} // namespace Nidium

#endif
