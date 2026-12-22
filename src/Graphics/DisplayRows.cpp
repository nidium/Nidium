/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/DisplayTree.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "Frontend/Context.h"
#include "Graphics/CanvasHandler.h"

/*
    Long lists : of a box with many children one under another, in something that scrolls, the ones that are far
    from what is seen have a box and nothing in it (DisplayNode::m_Away) : no canvas, text nor layout is made for
    what they have, as if it wasn't displayed. They are made when they come near, in the frame that shows them.

    The height of a row that is away is the one its style gives, or the one it had when it was last made, or the
    average of the ones that were. When one turns out to be another, above what is seen, the scroll follows : what
    is seen doesn't move.
*/

namespace Nidium {
namespace Graphics {

/* Fewer children than that are all made */
static constexpr int kMany = 50;
/* What a row is taken for until one was made */
static constexpr float kFirstGuess = 40;

static float Laid(float value)
{
    return std::isnan(value) ? 0 : value;
}

static bool Enabled()
{
    static const bool enabled = getenv("NIDIUM_NO_LAZY_ROWS") == nullptr;

    return enabled;
}

/* Whether the children of |box| can wait : called before they are looked at */
void DisplayTree::considerRows(DisplayNode *box)
{
    if (box->m_Long || box->m_NoWait || !Enabled() || (box->m_Style && box->m_Style->whole)) {
        return;
    }

    int count = 0;

    for (DisplayNode *child = box->m_First; child && count < kMany; child = child->m_Next) {
        count += child->m_Kind == DisplayNode::kElement;
    }

    if (count < kMany) {
        return;
    }

    /* One under another, as wide as the box : nothing else depends on what they have */
    if (box->m_Style && box->m_Style->layouts) {
        YGNodeConstRef node = box->m_Style->layouts->node(DisplayStyle::kInBlock, false);

        if (node && (YGNodeStyleGetFlexDirection(node) != YGFlexDirectionColumn || YGNodeStyleGetFlexWrap(node) != YGWrapNoWrap
                     || YGNodeStyleGetAlignItems(node) != YGAlignStretch)) {
            return;
        }
    } else if (box->m_Mode == DisplayStyle::kInFlex) {
        return;
    }

    bool scrolls = false;

    for (DisplayNode *up = box; up && !scrolls; up = up->m_Parent) {
        scrolls = up->m_Tree ? m_Host && m_Host->isScrollable(true) : up->m_Style && up->m_Style->scrollY;
    }

    if (scrolls) {
        box->m_Long = true;
        m_Longs.push_back({ box });
    }
}

bool DisplayTree::MayWait(const DisplayNode *row)
{
    const DisplayStyle &style = *row->m_Style;

    return !row->m_Leaf && !row->m_Foreign && !row->m_HasIntrinsic && !row->m_InlineLevel && !row->m_OutOfFlow
           && row->m_First && !style.scrollX && !style.scrollY && !style.script && !style.whole;
}

/* The height of a row whose content isn't made, when its style doesn't give it */
void DisplayTree::sizeAway(DisplayNode *row)
{
    YGNodeRef node      = row->m_Canvas->getYogaNode();
    const YGUnit height = YGNodeStyleGetHeight(node).unit;

    row->m_Guessed = height != YGUnitPoint && height != YGUnitPercent && std::isnan(YGNodeStyleGetAspectRatio(node));

    if (!row->m_Guessed) {
        return;
    }

    float size = row->m_LastHeight;

    if (std::isnan(size)) {
        size = kFirstGuess;

        for (const LongList &list : m_Longs) {
            if (list.box == row->m_Parent && list.count) {
                size = static_cast<float>(list.sum / list.count);
            }
        }
    }

    if (YGNodeStyleGetBoxSizing(node) != YGBoxSizingBorderBox) {
        for (YGEdge edge : { YGEdgeTop, YGEdgeBottom }) {
            const YGValue padding = YGNodeStyleGetPadding(node, edge);

            size -= (padding.unit == YGUnitPoint ? padding.value : 0) + Laid(YGNodeStyleGetBorder(node, edge));
        }
    }

    YGNodeStyleSetHeight(node, std::max(size, 0.f));
}

void DisplayTree::Wake(DisplayNode *row)
{
    if (row->m_Guessed) {
        /* (its style is given again to its Yoga node, when it has one) */
        YGNodeStyleSetHeightAuto(row->m_Canvas->getYogaNode());
        row->m_Fresh = true;
    }

    row->m_Away    = false;
    row->m_Guessed = false;
    row->m_Dirty   = true;
    Restructure(row);
}

void DisplayTree::putAway(DisplayNode *row)
{
    row->m_LastHeight = Laid(row->m_Canvas->getComputedHeight());

    for (DisplayNode *child = row->m_First; child; child = child->m_Next) {
        if (child->m_Kind == DisplayNode::kElement) {
            Drop(child);
        }
    }

    row->m_Away  = true;
    row->m_Dirty = true;
    Restructure(row);
}

void DisplayTree::forgetRows(DisplayNode *box)
{
    for (LongList &list : m_Longs) {
        if (list.anchor == box) {
            list.anchor = nullptr;
        }
    }

    if (box->m_Long) {
        box->m_Long = false;
        m_Longs.erase(std::find_if(m_Longs.begin(), m_Longs.end(), [box](const LongList &list) { return list.box == box; }));
    }
}

/* Every row of the list is made, which isn't a long one anymore */
void DisplayTree::wakeAll(DisplayNode *box)
{
    for (DisplayNode *row = box->m_First; row; row = row->m_Next) {
        if (row->m_Away) {
            Wake(row);
        }
    }

    this->forgetRows(box);
}

/*
    A layout goes through the whole list : one that is read at many places, by a script that measures its rows,
    is made at once.
*/
void DisplayNode::makeNow()
{
    static constexpr int kMostAsked = 8;

    DisplayTree *tree = this->tree();

    /* (nothing is laid out while the canvases are gone through) */
    if (!tree || tree->m_Longs.empty() || !tree->m_Host || tree->m_Context->isWalking()) {
        return;
    }

    /* A long list can be in the row of another one : from the outside */
    for (;;) {
        DisplayNode *row = nullptr;

        for (DisplayNode *up = m_Parent; up; up = up->m_Parent) {
            if (up->m_Away) {
                row = up;
            }
        }

        if (!row) {
            return;
        }

        DisplayNode *list = row->m_Parent;
        bool all          = true;

        for (DisplayTree::LongList &known : tree->m_Longs) {
            if (known.box == list) {
                all = ++known.asked > kMostAsked;
            }
        }

        if (all) {
            list->m_NoWait = true;
            tree->wakeAll(list);
        } else {
            DisplayTree::Wake(row);
        }

        tree->flush();
        tree->m_Context->getRootHandler()->computeLayoutPositions();

        /* The boxes in its texts, as after the layout of a frame */
        for (int pass = 0; pass < 4 && tree->placeAtoms(); pass++) {
            tree->flush();
            tree->m_Context->getRootHandler()->computeLayoutPositions();
        }

        tree->requestFrame();
    }
}

/* After the layout : the rows that are near what is seen are made. True when some have to be laid out. */
bool DisplayTree::placeRows()
{
    bool again = false;

    for (size_t i = 0; i < m_Longs.size(); i++) {
        LongList &list   = m_Longs[i];
        DisplayNode *box = list.box;

        if (!box->m_Canvas) {
            continue;
        }

        /* Where the list is in what scrolls it */
        CanvasHandler *view = box->m_Canvas;
        float offset        = 0;

        while (view && !view->isScrollable(true)) {
            offset += Laid(view->getComputedTop());
            view = view->getParent();
        }

        const auto &items = box->m_Children;
        auto topOf        = [](const DisplayItem *item) { return Laid(item->m_Canvas->getComputedTop()); };
        auto bottomOf     = [&](const DisplayItem *item) { return topOf(item) + Laid(item->m_Canvas->getComputedHeight()); };
        size_t count      = items.size();

        /* The ones out of the flow come last */
        while (count && !items[count - 1]->m_IsRun && static_cast<DisplayNode *>(items[count - 1])->m_OutOfFlow) {
            count--;
        }

        if (!view || (box->m_Style && box->m_Style->whole)) {
            /* Nothing scrolls it anymore, or its style says so */
            for (size_t k = 0; k < count && !again; k++) {
                again = !items[k]->m_IsRun && static_cast<DisplayNode *>(items[k])->m_Away;
            }

            this->wakeAll(box);
            i--;
            continue;
        }

        if (list.anchor) {
            /* What was made above took another place than the one it had */
            const float by = list.anchor->m_Canvas ? topOf(list.anchor) - list.anchorTop : 0;

            if (std::fabs(by) >= 0.5f) {
                view->setScrollTop(std::max(view->getScrollTop() + by, 0.));
            }

            list.anchor = nullptr;
        }

        const float height = Laid(view->getComputedHeight()), top = static_cast<float>(view->getScrollTop()) - offset;
        const float from = top - height, to = top + height * 2;
        auto at = [&](float y) {
            return static_cast<size_t>(std::partition_point(items.begin(), items.begin() + count,
                                                            [&](const DisplayItem *item) { return bottomOf(item) <= y; })
                                       - items.begin());
        };
        const bool knew = list.count > 0;
        bool changed    = false;

        for (size_t k = at(from); k < count && topOf(items[k]) < to; k++) {
            DisplayNode *row = items[k]->m_IsRun ? nullptr : static_cast<DisplayNode *>(items[k]);

            if (!row) {
                continue;
            }

            if (row->m_Fresh) {
                row->m_Fresh = false;
                list.sum += Laid(row->m_Canvas->getComputedHeight());
                list.count++;
            }
        }

        const size_t seen = at(top);

        auto hold = [&]() {
            if (!changed && top > 0 && seen < count && !items[seen]->m_IsRun) {
                list.anchor    = static_cast<DisplayNode *>(items[seen]);
                list.anchorTop = topOf(items[seen]);
            }

            changed = true;
        };

        if (!knew && list.count) {
            /* The first ones that were made say what the others are taken for */
            for (size_t k = 0; k < count; k++) {
                DisplayNode *row = items[k]->m_IsRun ? nullptr : static_cast<DisplayNode *>(items[k]);

                if (row && row->m_Away && row->m_Guessed && std::isnan(row->m_LastHeight)) {
                    hold();
                    row->m_Dirty = true;
                    this->queue(row);
                }
            }
        }

        /*
            The layout goes through the whole list each time a row is made : a screen ahead is, once one is
            missing near what is seen, rather than one row at each frame
        */
        bool missing = false;

        for (size_t k = at(top - height / 4); k < count && topOf(items[k]) < top + height * 1.25f && !missing; k++) {
            missing = !items[k]->m_IsRun && static_cast<DisplayNode *>(items[k])->m_Away;
        }

        if (!changed && missing) {
            for (size_t k = at(from); k < count && topOf(items[k]) < to; k++) {
                DisplayNode *row = items[k]->m_IsRun ? nullptr : static_cast<DisplayNode *>(items[k]);

                if (row && row->m_Away) {
                    hold();
                    Wake(row);
                }
            }
        }

        if (!changed && std::fabs(top - list.swept) > height * 3) {
            /* What is far from what is seen by now isn't kept */
            list.swept = top;

            for (size_t k = 0; k < count; k++) {
                DisplayNode *row = items[k]->m_IsRun ? nullptr : static_cast<DisplayNode *>(items[k]);

                if (row && !row->m_Away && !row->m_NeedSync && MayWait(row)
                    && (bottomOf(row) < top - height * 2 || topOf(row) > top + height * 3)) {
                    this->putAway(row);
                    m_Context->requestFrame();
                }
            }
        }

        if (changed) {
            again = true;
            /* If the passes of this frame aren't enough */
            m_Context->requestFrame();
        }
    }

    return again;
}

} // namespace Graphics
} // namespace Nidium
