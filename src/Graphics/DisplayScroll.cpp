/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
/*
    What the boxes of a DisplayTree scroll : their position and its limits, the bar that shows where they are,
    what the mouse does to it, and what brings an element into view.
*/
#include "Graphics/DisplayScroll.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include <ape_timers_next.h>

#include "Frontend/Context.h"
#include "Graphics/BoxLayers.h"
#include "Graphics/DisplayTree.h"

namespace Nidium {
namespace Graphics {

/* How wide the side of a box where its bar is : the mouse there is on the bar */
static const float kLane = 15;
/* How long a bar stays once nothing scrolls, how long it takes to go, and its steps (ms) */
static const double kShown = 900, kFade = 200;
static const int kFadeStep = 40;

static double Now()
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static float Laid(float value)
{
    return std::isnan(value) ? 0 : value;
}

// {{{ DisplayNode
bool DisplayNode::scrolls() const
{
    return m_Scroll && m_Scroll->tree && m_Canvas;
}

void DisplayNode::scrollPosition(double *left, double *top) const
{
    const bool known = this->scrolls();

    *left = known ? m_Canvas->getScrollLeft() : 0;
    *top  = known ? m_Canvas->getScrollTop() : 0;
}

void DisplayNode::scrollTo(const double *left, const double *top)
{
    if (!m_Canvas) {
        /* It may just have been added */
        if (DisplayTree *tree = this->tree()) {
            tree->layOut(true);
        }
    }

    if (!this->scrolls()) {
        return;
    }

    if (left && std::isfinite(*left)) {
        m_Canvas->setScrollLeft(std::max(std::floor(*left + 0.5), 0.));
    }

    if (top && std::isfinite(*top)) {
        const double to = std::max(std::floor(*top + 0.5), 0.);
        float width, height;

        /* "scrollTop = scrollHeight" : its end, with what was added since the last layout */
        this->innerSize(true, &width, &height);
        m_Scroll->atEnd   = to > 0 && to == height;
        m_Scroll->endWalk = m_Scroll->tree->m_Context->getWalk();

        const bool laid = m_Scroll->tree->layOut();

        if (!this->scrolls()) {
            return;
        }

        m_Canvas->setScrollTop(to);
        /* It goes there, whatever was seen : what is there is what stays from now on */
        DisplayTree::SetAnchor(this, laid ? DisplayTree::AnchorOf(this) : nullptr);
    }

    m_Scroll->tree->requestFrame();
}

void DisplayNode::innerSize(bool content, float *width, float *height) const
{
    *width = *height = 0;

    if (!m_Canvas || m_Span) {
        return;
    }

    YGNodeConstRef node = m_Canvas->getYogaNode();
    float across = Laid(m_Canvas->getComputedWidth()), along = Laid(m_Canvas->getComputedHeight());

    if (content) {
        across = std::max<float>(roundf(across), m_Canvas->getContentWidth());
        along  = std::max<float>(roundf(along), m_Canvas->getContentHeight());
    }

    *width  = std::max(roundf(across - YGNodeLayoutGetBorder(node, YGEdgeLeft) - YGNodeLayoutGetBorder(node, YGEdgeRight)), 0.f);
    *height = std::max(roundf(along - YGNodeLayoutGetBorder(node, YGEdgeTop) - YGNodeLayoutGetBorder(node, YGEdgeBottom)), 0.f);
}

/* How far to scroll for [start, end] to be where |how| says in [from, to] */
static float Distance(float start, float end, float from, float to, DisplayNode::Align how)
{
    switch (how) {
        case DisplayNode::kStart:
            return start - from;
        case DisplayNode::kEnd:
            return end - to;
        case DisplayNode::kCenter:
            return (start + end) / 2 - (from + to) / 2;
        default:
            /* Larger than what is seen : its start */
            return start < from || end - start > to - from ? start - from : (end > to ? end - to : 0);
    }
}

bool DisplayNode::scrollIntoView(Align block, Align inlines, float margin)
{
    float left, top, width, height;

    /* With what was just added, or scrolled */
    if (DisplayTree *tree = this->tree()) {
        tree->layOut();
        this->makeNow(true);
        tree->m_Context->replace();
    }

    if (!this->bounds(&left, &top, &width, &height)) {
        return false;
    }

    SkRect rect = SkRect::MakeXYWH(left, top, width, height);
    /* Where |rect| is : in what scrolls it, a transform between both moves it */
    CanvasHandler *from = this->shownIn();

    for (DisplayNode *box = m_Parent; box; box = box->m_Parent) {
        if (!box->scrolls()) {
            continue;
        }

        CanvasHandler *canvas = box->m_Canvas;

        from->layoutTo(canvas, &rect);
        from   = canvas;
        left   = rect.left() - margin;
        top    = rect.top() - margin;
        width  = rect.width() + margin * 2;
        height = rect.height() + margin * 2;

        const float viewLeft = canvas->getPropLeftAbsolute(), viewTop = canvas->getPropTopAbsolute();
        const float viewWidth = Laid(canvas->getComputedWidth()), viewHeight = Laid(canvas->getComputedHeight());
        auto show = [](double before, double by, double range) {
            return by == 0 ? before : std::min(std::max(std::floor(before + by + 0.5), 0.), std::max(range, before));
        };

        canvas->measureContent();

        if (canvas->isScrollable(true)) {
            const double before = canvas->getScrollTop();
            const double after  = show(before, Distance(top, top + height, viewTop, viewTop + viewHeight, block),
                                       canvas->getScrollRange(true));

            box->scrollTo(nullptr, after != before ? &after : nullptr);
            rect.offset(0, before - canvas->getScrollTop());
        }

        if (canvas->isScrollable(false)) {
            const double before = canvas->getScrollLeft();
            const double after  = show(before, Distance(left, left + width, viewLeft, viewLeft + viewWidth, inlines),
                                       canvas->getScrollRange(false));

            box->scrollTo(after != before ? &after : nullptr, nullptr);
            rect.offset(before - canvas->getScrollLeft(), 0);
        }
    }

    /* It stays where it's shown : the rows of a long list above it take another place once they are made */
    DisplayNode *at = this;

    for (DisplayNode *box = m_Parent; box; box = box->m_Parent) {
        if (!at->m_Canvas) {
            at = box;
        } else if (box->scrolls() && box->m_Canvas->isScrollable(true)) {
            DisplayTree::SetAnchor(box, at);

            if (box->m_Scroll->anchor) {
                box->m_Scroll->target     = true;
                box->m_Scroll->targetWalk = box->m_Scroll->tree->m_Context->getWalk();
            }

            at = box;
        }
    }

    return true;
}

void DisplayNode::setKeepsWheel(bool keeps)
{
    if (m_Canvas) {
        m_Canvas->setKeepsScroll(keeps);
    }
}
// }}}

// {{{ DisplayTree : the boxes that scroll
void DisplayTree::requestFrame()
{
    m_Context->requestFrame();
}

void DisplayTree::follow(DisplayNode *box)
{
    if (!box->m_Scroll) {
        box->m_Scroll = std::make_unique<DisplayScroll>();
    }

    DisplayScroll &scroll = *box->m_Scroll;

    if (scroll.tree == this) {
        return;
    }

    if (scroll.tree) {
        scroll.tree->unfollow(box);
    }

    scroll.tree  = this;
    scroll.index = m_Scrollers.size();
    m_Scrollers.push_back(box);
}

/* It isn't displayed anymore. Where it was scrolled is kept : a box that is moved comes back. */
void DisplayTree::unfollow(DisplayNode *box)
{
    DisplayScroll *scroll = box->m_Scroll.get();

    if (!scroll || scroll->tree != this) {
        return;
    }

    SetAnchor(box, nullptr);

    DisplayNode *last = m_Scrollers.back();

    m_Scrollers[scroll->index] = last;
    last->m_Scroll->index      = scroll->index;
    m_Scrollers.pop_back();
    scroll->tree  = nullptr;
    scroll->until = 0;

    if (scroll->bar) {
        scroll->bar->setPropOpacity(0);
    }

    if (m_BarOver == box) {
        m_BarOver = nullptr;
    }

    if (m_BarDrag.box == box) {
        m_BarDrag.box = nullptr;
    }
}

/* The canvas of |box| is about to go, or to be another one : its bar goes, its position is for the next */
void DisplayTree::KeepScroll(DisplayNode *box)
{
    DisplayScroll *scroll = box->m_Scroll.get();

    if (!scroll) {
        return;
    }

    if (box->m_Scrolls && box->m_Canvas && !scroll->restore) {
        scroll->savedLeft = box->m_Canvas->getScrollLeft();
        scroll->savedTop  = box->m_Canvas->getScrollTop();
        scroll->restore   = true;
    }

    if (scroll->tree) {
        scroll->tree->unfollow(box);
    }

    scroll->bar.reset();
    box->m_Scrolls = false;
}

/* What the style of |box|, which has its canvas, says of what it scrolls */
void DisplayTree::setScrolls(DisplayNode *box, bool horizontal, bool vertical)
{
    CanvasHandler *canvas = box->m_Canvas;

    if (!horizontal && !vertical) {
        if (box->m_Scrolls) {
            KeepScroll(box);
            box->m_Scroll.reset();
            canvas->setScrollable(false, false);
            canvas->setScrollTop(0);
            canvas->setScrollLeft(0);
        }

        return;
    }

    canvas->setScrollable(horizontal, vertical);
    box->m_Scrolls = true;
    this->follow(box);

    DisplayScroll &scroll = *box->m_Scroll;

    if (scroll.restore) {
        scroll.restore = false;
        canvas->setScrollLeft(scroll.savedLeft);
        canvas->setScrollTop(scroll.savedTop);
        scroll.toldLeft = scroll.shownLeft = scroll.savedLeft;
        scroll.toldTop = scroll.shownTop = scroll.savedTop;
    }
}

/* The canvas of the tree is the one of who made it, who says if it scrolls */
void DisplayTree::followHost()
{
    if (m_Host->isScrollable(true) || m_Host->isScrollable(false)) {
        this->follow(m_Root);
    } else if (m_Root->m_Scroll) {
        this->unfollow(m_Root);
        m_Root->m_Scroll.reset();
    }
}

/* The window does what the root element says at its ends, or else what one of its children (the body) does */
void DisplayTree::overscrollHost()
{
    auto x = CanvasHandler::kOverscroll_Auto, y = x;

    auto take = [&](const DisplayNode *node) {
        if (node->m_Style) {
            x = x == CanvasHandler::kOverscroll_Auto && !node->m_Style->scrollX ? node->m_Style->overscrollX : x;
            y = y == CanvasHandler::kOverscroll_Auto && !node->m_Style->scrollY ? node->m_Style->overscrollY : y;
        }
    };

    for (const DisplayNode *root = m_Root->m_First; root; root = root->m_Next) {
        take(root);

        for (const DisplayNode *child = root->m_First; child; child = child->m_Next) {
            take(child);
        }
    }

    m_Host->setOverscroll(x, y);
}

std::vector<DisplayNode *> DisplayTree::takeScrolled()
{
    std::vector<DisplayNode *> scrolled;

    for (DisplayNode *box : m_Scrollers) {
        DisplayScroll &scroll = *box->m_Scroll;
        double left, top;

        box->scrollPosition(&left, &top);

        if (left != scroll.toldLeft || top != scroll.toldTop) {
            scroll.toldLeft = left;
            scroll.toldTop  = top;
            scrolled.push_back(box);
        }
    }

    return scrolled;
}

/* {{{ What is seen stays where it is when something above it is added, goes, or changes its size */

/* Where |node| is in what |box| scrolls, NAN when it isn't in it */
float DisplayTree::TopIn(const DisplayNode *box, const DisplayNode *node)
{
    float top = 0;

    for (const CanvasHandler *canvas = node->m_Canvas; canvas; canvas = canvas->getParent()) {
        if (canvas == box->m_Canvas) {
            return top;
        }

        top += Laid(canvas->getComputedTop());
    }

    return NAN;
}

void DisplayTree::SetAnchor(DisplayNode *box, DisplayNode *anchor)
{
    DisplayScroll &scroll = *box->m_Scroll;

    if (scroll.anchor) {
        scroll.anchor->m_Anchor = false;
    }

    scroll.anchor        = nullptr;
    scroll.target        = false;
    scroll.anchorChanged = false;

    const float top = anchor ? TopIn(box, anchor) : NAN;

    if (!std::isnan(top)) {
        anchor->m_Anchor   = true;
        scroll.anchor      = anchor;
        scroll.anchorTop   = top;
        scroll.anchorAmong = anchor->m_Holder ? static_cast<DisplayNode *>(anchor->m_Holder)->m_Children.size() : 0;
    }
}

/* It isn't displayed anymore */
void DisplayTree::forgetAnchor(DisplayNode *anchor)
{
    for (DisplayNode *box : m_Scrollers) {
        if (box->m_Scroll->anchor == anchor) {
            SetAnchor(box, nullptr);
        }
    }
}

/*
    The first thing that is seen in |box| : of what is larger than half of what is seen and starts above it, the
    first thing inside. Null for none, and at the start of what is scrolled : what is added there is seen.
*/
DisplayNode *DisplayTree::AnchorOf(const DisplayNode *box)
{
    static constexpr size_t kFew = 64;

    const float height = Laid(box->m_Canvas->getComputedHeight());
    const float top    = static_cast<float>(box->m_Canvas->getScrollTop());

    if (top <= 0 || (box->m_Style && box->m_Style->noAnchor)) {
        return nullptr;
    }

    DisplayNode *found   = nullptr;
    const DisplayNode *in = box;
    float offset         = 0;

    for (;;) {
        const auto &items = in->m_Children;
        auto topOf        = [&](const DisplayItem *item) { return offset + Laid(item->m_Canvas->getComputedTop()); };
        /* (not one of which only the edge is seen) */
        auto above = [&](const DisplayItem *item) {
            return !item->m_Canvas || topOf(item) + Laid(item->m_Canvas->getComputedHeight()) <= top + 1;
        };
        size_t i = items.size() > kFew ? std::partition_point(items.begin(), items.end(), above) - items.begin() : 0;
        DisplayNode *next = nullptr;

        for (size_t looked = 0; i < items.size() && !next && looked < kFew; i++, looked++) {
            DisplayNode *item = items[i]->m_IsRun ? nullptr : static_cast<DisplayNode *>(items[i]);

            if (!item || item->m_OutOfFlow || !item->m_Style || item->m_Style->noAnchor || above(item)) {
                continue;
            }

            if (topOf(item) >= top + height) {
                break;
            }

            next = item;
        }

        if (!next) {
            return found;
        }

        found = next;

        if (topOf(next) >= top || next->m_Foreign || next->m_Away || next->m_Children.empty()
            || (next->m_Scrolls && next->m_Canvas->isScrollable(true))
            || (!next->m_Long && Laid(next->m_Canvas->getComputedHeight()) <= height / 2)) {
            return found;
        }

        offset = topOf(next);
        in     = next;
    }
}

/* After a layout : each box is scrolled by what its anchor moved. |choose| : then has the one of where it is now. */
void DisplayTree::holdAnchors(bool choose)
{
    for (DisplayNode *box : m_Scrollers) {
        DisplayScroll &scroll = *box->m_Scroll;
        CanvasHandler *canvas = box->m_Canvas;

        if (!canvas || !canvas->isScrollable(true)) {
            continue;
        }

        if (scroll.anchor && !scroll.target && box->m_Style && box->m_Style->noAnchor) {
            /* Its style just said so */
            SetAnchor(box, nullptr);
        }

        if (scroll.anchor) {
            const float top = TopIn(box, scroll.anchor), by = top - scroll.anchorTop;
            const size_t among
                = scroll.anchor->m_Holder ? static_cast<DisplayNode *>(scroll.anchor->m_Holder)->m_Children.size() : 0;
            /*
                The rows a script fills again as it scrolls, under a box that takes the place of the ones before : it
                isn't what was seen anymore
            */
            const bool another = scroll.anchorChanged && !scroll.target && among == scroll.anchorAmong;

            if (std::isnan(top)) {
                SetAnchor(box, nullptr);
            } else if (std::fabs(by) >= 0.5f) {
                if (canvas->getScrollTop() > 0 && !another) {
                    canvas->setScrollTop(std::max(canvas->getScrollTop() + by, 0.));
                }

                scroll.anchorTop = top;
            }

            scroll.anchorAmong   = among;
            scroll.anchorChanged = false;
        }

        if (choose && !(scroll.target && scroll.anchor && m_Context->getWalk() <= scroll.targetWalk)) {
            SetAnchor(box, AnchorOf(box));
        }
    }
}
/* }}} */

/*
    The boxes that a script scrolled to their end are there, now that what they have is laid out, and so are the ones
    that have less than what they were scrolled by
*/
void DisplayTree::holdEnds()
{
    for (DisplayNode *box : m_Scrollers) {
        DisplayScroll &scroll = *box->m_Scroll;

        if (!box->m_Canvas) {
            continue;
        }

        if (scroll.atEnd && m_Context->getWalk() > scroll.endWalk) {
            scroll.atEnd = false;
        }

        if (!scroll.atEnd) {
            const double top = box->m_Canvas->getScrollTop();

            if (top <= 0 || top <= box->m_Canvas->getScrollRange(true)) {
                continue;
            }

            /* What is known of what it has is from the last frame : it may have more since */
            box->m_Canvas->measureContent();

            if (top <= box->m_Canvas->getScrollRange(true)) {
                continue;
            }

            scroll.atEnd   = true;
            scroll.endWalk = m_Context->getWalk();
        }

        box->m_Canvas->measureContent();
        box->m_Canvas->setScrollTop(box->m_Canvas->getScrollRange(true));
    }
}

/* After the layout : positions come back in their limits, bars follow. True when one was made : it has no place yet. */
bool DisplayTree::placeScrolls()
{
    bool again = false;

    this->holdEnds();

    for (DisplayNode *box : m_Scrollers) {
        CanvasHandler *canvas = box->m_Canvas;
        DisplayScroll &scroll = *box->m_Scroll;

        if (!canvas) {
            continue;
        }

        double left = canvas->getScrollLeft(), top = canvas->getScrollTop();

        if ((top > 0 && top > canvas->getScrollRange(true)) || (left > 0 && left > canvas->getScrollRange(false))) {
            /* What is known of what it has is from the last frame : it may have more since */
            canvas->measureContent();

            const double mostLeft = canvas->getScrollRange(false), mostTop = canvas->getScrollRange(true);

            if (left > mostLeft) {
                canvas->setScrollLeft(left = mostLeft);
            }

            if (top > mostTop) {
                canvas->setScrollTop(top = mostTop);
            }
        }

        if (left != scroll.toldLeft || top != scroll.toldTop) {
            /* Told before the next layout */
            m_Context->requestFrame();
        }

        if (left != scroll.shownLeft || top != scroll.shownTop) {
            scroll.shownLeft = left;
            scroll.shownTop  = top;
            again            = this->showBar(box) || again;
        } else if (scroll.until != 0) {
            /* The box, or what it has, may have another size */
            this->paintBar(box);
        }
    }

    return again;
}
// }}}

// {{{ DisplayTree : the bars
/* False when all of what the box has is seen, or when it's too small for a bar */
bool DisplayTree::BarOf(const DisplayNode *box, Bar *bar)
{
    const CanvasHandler *canvas = box->m_Canvas;

    if (!box->scrolls() || !canvas->isScrollable(true)) {
        return false;
    }

    const float height = Laid(canvas->getComputedHeight()), content = canvas->getContentHeight();

    if (content <= height + 1 || height < 40) {
        return false;
    }

    bar->height = height;
    bar->range  = content - height;
    bar->size   = std::max(roundf(height * height / content), 28.f);
    bar->room   = height - bar->size - 4;
    bar->top    = 2 + roundf(std::min(canvas->getScrollTop() / bar->range, 1.) * bar->room);

    return true;
}

/* Paints the bar of |box| when it isn't what it shows already */
void DisplayTree::paintBar(DisplayNode *box)
{
    DisplayScroll &scroll = *box->m_Scroll;
    const bool wide       = m_BarOver == box || m_BarDrag.box == box;
    const bool pressed    = m_BarDrag.box == box && m_BarDrag.thumb;
    Bar at;

    if (!scroll.bar) {
        return;
    }

    if (!BarOf(box, &at)) {
        at.top  = -1;
        at.size = 0;
    }

    if (at.top == scroll.thumbTop && at.size == scroll.thumbSize && wide == scroll.wide && pressed == scroll.pressed) {
        return;
    }

    scroll.thumbTop  = at.top;
    scroll.thumbSize = at.size;
    scroll.wide      = wide;
    scroll.pressed   = pressed;

    auto content = std::make_shared<BoxContent>();
    auto thumb   = std::make_shared<BoxThumb>();

    thumb->top     = at.top;
    thumb->size    = at.size;
    thumb->wide    = wide;
    thumb->pressed = pressed;
    content->thumb = std::move(thumb);
    scroll.bar->setBox(nullptr, nullptr, std::move(content));
}

/*
    Shown while the box is scrolled and a moment after, and as long as the mouse is over it or drags it : it's
    then wider, on a track. True when its canvas was made.
*/
bool DisplayTree::showBar(DisplayNode *box)
{
    DisplayScroll &scroll = *box->m_Scroll;
    bool made             = false;
    Bar at;

    m_Context->requestFrame();

    if (!BarOf(box, &at)) {
        scroll.until = 0;

        if (scroll.bar) {
            scroll.bar->setPropOpacity(0);
        }

        return false;
    }

    if (!scroll.bar) {
        /* Along the right edge, inside the border. Not scrolled, nor a part of what is : it would never end. */
        static YGNodeRef node = nullptr;

        if (!node) {
            node = YGNodeNewWithConfig(CanvasHandler::StandardLayoutConfig());
            YGNodeStyleSetPositionType(node, YGPositionTypeAbsolute);
            YGNodeStyleSetPosition(node, YGEdgeRight, 0);
            YGNodeStyleSetPosition(node, YGEdgeTop, 0);
            YGNodeStyleSetPosition(node, YGEdgeBottom, 0);
            YGNodeStyleSetWidth(node, kLane);
            YGNodeStyleSetOverflow(node, YGOverflowHidden);
        }

        scroll.bar.reset(this->newCanvas());
        scroll.bar->setLayoutFrom(node);
        scroll.bar->setFixedInParent(true);
        box->m_Canvas->addChild(scroll.bar.get());
        scroll.thumbTop = -1;
        made            = true;
    }

    this->paintBar(box);
    scroll.bar->setPropOpacity(1);

    if (scroll.wide) {
        /* Until the mouse leaves it */
        scroll.until = INFINITY;
    } else {
        scroll.until = Now() + kShown;

        if (!m_BarTimer) {
            m_BarTimer = APE_timer_create(m_Context->getAPE(), static_cast<int>(kShown), DisplayTree::FadeBars, this);
        }
    }

    return made;
}

bool DisplayTree::BarInfoOf(const DisplayNode *box, BarInfo *info)
{
    const DisplayScroll *scroll = box->m_Scroll.get();

    if (!scroll || !scroll->bar) {
        return false;
    }

    CanvasHandler *bar = scroll->bar.get();

    *info = { static_cast<float>(bar->getPropOpacity()), scroll->thumbTop, scroll->thumbSize, bar->getComputedLeft(),
              bar->getComputedTop(), bar->getComputedWidth(), bar->getComputedHeight(), scroll->wide };

    return true;
}

/* A timer : what it returns is when it's called again, 0 for never */
int DisplayTree::FadeBars(void *arg)
{
    DisplayTree *tree = static_cast<DisplayTree *>(arg);
    const double now  = Now();
    double next       = INFINITY;

    for (DisplayNode *box : tree->m_Scrollers) {
        DisplayScroll &scroll = *box->m_Scroll;

        /* Not the ones the mouse keeps */
        if (scroll.until == 0 || std::isinf(scroll.until)) {
            continue;
        }

        if (now < scroll.until) {
            next = std::min(next, scroll.until - now);
            continue;
        }

        const double opacity = std::max(1 - (now - scroll.until) / kFade, 0.);

        scroll.bar->setPropOpacity(opacity);
        tree->m_Context->requestFrame();

        if (opacity > 0) {
            next = kFadeStep;
        } else {
            scroll.until = 0;
        }
    }

    if (std::isinf(next)) {
        tree->m_BarTimer = nullptr;

        return 0;
    }

    return std::max(static_cast<int>(std::ceil(next)), 1);
}

void DisplayTree::stopBars()
{
    if (m_BarTimer) {
        APE_timer_destroy(m_Context->getAPE(), m_BarTimer);
        m_BarTimer = nullptr;
    }
}

/* The box whose bar is at a point of the window, shown or not */
DisplayNode *DisplayTree::laneAt(float x, float y)
{
    auto onLane = [x, y](const DisplayNode *box) {
        Bar bar;

        if (!box->m_Canvas || !BarOf(box, &bar)) {
            return false;
        }

        CanvasHandler *canvas = box->m_Canvas;
        const float right     = canvas->getPropLeftAbsolute() + Laid(canvas->getComputedWidth());
        const float top       = canvas->getPropTopAbsolute();
        float inX = x, inY = y;

        return canvas->windowToLayout(&inX, &inY) && inX >= right - kLane && inX < right && inY >= top
               && inY < top + bar.height;
    };

    /* Each move of the mouse asks : what is there is only looked for when a bar could be */
    if (std::none_of(m_Scrollers.begin(), m_Scrollers.end(), onLane)) {
        return nullptr;
    }

    /* (something can be over the bar) */
    DisplayNode *node = this->nodeAt(x, y);

    for (node = node ? node : m_Root; node; node = node->m_Parent) {
        if (onLane(node)) {
            return node;
        }
    }

    return nullptr;
}

void DisplayTree::overBar(DisplayNode *box)
{
    DisplayNode *old = m_BarOver;

    if (old == box) {
        return;
    }

    m_BarOver = box;

    /* (one that is made here gets its place from the layout of the frame that is asked) */
    if (old) {
        this->showBar(old);
    }

    if (box) {
        this->showBar(box);
    }
}

DisplayNode *DisplayTree::barEvent(BarEvent type, float x, float y, int button)
{
    const uint32_t mask = 1u << std::min(std::max(button, 0), 31);

    if (!m_Root || !m_Host) {
        return nullptr;
    }

    if (type == kLeave) {
        if (!m_BarDrag.box) {
            this->overBar(nullptr);
        }

        return nullptr;
    }

    if (m_BarDrag.box && type != kPress) {
        DisplayNode *box = m_BarDrag.box;
        Bar bar;

        if (type == kMove && m_BarDrag.thumb && BarOf(box, &bar) && bar.room > 0 && box->m_Canvas->windowToLayout(&x, &y)) {
            const double top = std::min(std::max(m_BarDrag.top + (y - m_BarDrag.y) * bar.range / bar.room, 0.),
                                        static_cast<double>(bar.range));

            box->scrollTo(nullptr, &top);
        } else if (type == kRelease) {
            m_BarDrag.box = nullptr;
            this->overBar(this->laneAt(x, y));
            this->showBar(box);
        }

        return type == kWheel ? nullptr : box;
    }

    /* A press while one is dragged : its release never came */
    m_BarDrag.box = nullptr;

    if (m_Pressed && type != kPress) {
        /* Something else is dragged over it */
        this->overBar(nullptr);

        if (type == kRelease) {
            m_Pressed &= ~mask;
        }

        return nullptr;
    }

    DisplayNode *box = this->laneAt(x, y);

    this->overBar(box);

    if (!box || type == kWheel || (button != 0 && type != kMove)) {
        if (type == kPress) {
            m_Pressed |= mask;
        }

        return nullptr;
    }

    Bar bar;

    if (type == kPress && BarOf(box, &bar) && box->m_Canvas->windowToLayout(&x, &y)) {
        const float at   = y - box->m_Canvas->getPropTopAbsolute();
        const double top = box->m_Canvas->getScrollTop();

        m_BarDrag = { box, at >= bar.top && at < bar.top + bar.size, y, top };

        if (!m_BarDrag.thumb) {
            /* Above or under it : nearly as much as what is seen */
            const double page = top + (at < bar.top ? -1 : 1) * std::floor(bar.height * 0.9 + 0.5);
            const double to   = std::min(std::max(page, 0.), static_cast<double>(bar.range));

            box->scrollTo(nullptr, &to);
        }

        this->showBar(box);
    }

    return box;
}
// }}}

} // namespace Graphics
} // namespace Nidium
