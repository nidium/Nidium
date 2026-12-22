/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_displayscroll_h__
#define graphics_displayscroll_h__

#include <cstdint>
#include <memory>

#include "Graphics/CanvasHandler.h"

namespace Nidium {
namespace Graphics {

class DisplayNode;
class DisplayTree;

/*
    An element that scrolls what it has (DisplayStyle::scrollX and scrollY), or the root of a tree whose canvas
    scrolls. Where it is is what its canvas says : what is here is its bar, and what was told of it.
*/
struct DisplayScroll
{
    /* The tree that follows it, null while it isn't displayed, and its place in DisplayTree::m_Scrollers */
    DisplayTree *tree = nullptr;
    size_t index      = 0;

    /* The position takeScrolled() told, and the one the bar was shown for */
    double toldLeft = 0, toldTop = 0;
    double shownLeft = 0, shownTop = 0;

    /*
        What doesn't move while something above it changes : the first thing that is seen, where it was in what is
        scrolled, and how many its parent had (DisplayTree::holdAnchors())
    */
    DisplayNode *anchor = nullptr;
    float anchorTop     = 0;
    size_t anchorAmong  = 0;
    /* What it has changed since */
    bool anchorChanged = false;
    /* It was brought into view : the anchor until that walk */
    bool target         = false;
    uint64_t targetWalk = 0;

    /* The walk until which it stays at its end, whatever is added to it : a script set its position to the height
       of what it had, before the layout (DisplayTree::holdEnds()) */
    uint64_t endWalk = 0;
    bool atEnd       = false;

    /* Its canvas went (display: none) : the next one is scrolled as it was */
    bool restore     = false;
    double savedLeft = 0, savedTop = 0;

    /* {{{ The bar : a canvas over the right side of the box, not a part of what it scrolls */
    std::unique_ptr<CanvasHandler> bar;
    /* When it starts to go : 0 when it isn't shown, infinity as long as the mouse keeps it */
    double until = 0;
    /* What it shows */
    float thumbTop = -1, thumbSize = 0;
    bool wide = false, pressed = false;
    /* }}} */
};

} // namespace Graphics
} // namespace Nidium

#endif
