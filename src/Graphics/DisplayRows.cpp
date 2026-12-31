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

    The height of a row that is away is the one its style gives, or the one it had when it was last made, or a guess
    from the ones that look like it that were : their average, and what their text adds to it (Measured). When one
    turns out to be another, above what is seen, the scroll follows (DisplayTree::holdAnchors()).
*/

namespace Nidium {
namespace Graphics {

/* Fewer children than that are all made */
static constexpr int kMany = 50;
/* What a row is taken for until one was made */
static constexpr float kFirstGuess = 40;

/* The kinds of rows a list is measured by */
static constexpr size_t kMostKinds = 64;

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
        /* (what is placed on its own isn't a row) */
        count += child->m_Kind == DisplayNode::kElement
                 && !(child->m_Style && child->m_Style->outOfFlow);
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
           && row->m_First && !style.scrollX && !style.scrollY && !style.whole
           && !row->m_Moving && style.matrix.isIdentity();
}

void DisplayTree::LongList::Measured::add(double h, double t)
{
    count++;
    height += h;
    text += t;
    textHeight += h * t;
    textText += t * t;
}

float DisplayTree::LongList::Measured::guess(double t) const
{
    const double mean = height / count;

    if (count < 4) {
        return static_cast<float>(mean);
    }

    const double spread = textText - text * text / count;
    const double slope  = spread > count ? (textHeight - text * height / count) / spread : 0;

    /* (more text never makes a row less high) */
    return static_cast<float>(std::max(mean + std::max(slope, 0.) * (t - text / count), 0.));
}

/*
    The rows that look alike : of the same style, with children of the same styles. Styles are shared by what has the
    same values ; one that is gone and whose address is used again only makes a guess worse.
*/
uint64_t DisplayTree::KindOf(const DisplayNode *row)
{
    uint64_t kind = 0;
    int most      = 8;
    auto mix      = [&kind](uint64_t with) {
        kind = (kind ^ with) * 0x9E3779B97F4A7C15ull;
        kind ^= kind >> 32;
    };

    mix(reinterpret_cast<uintptr_t>(row->m_Style.get()));

    for (const DisplayNode *child = row->m_First; child && most; child = child->m_Next, most--) {
        mix(child->m_Kind == DisplayNode::kElement ? reinterpret_cast<uintptr_t>(child->m_Style.get()) : 1);
    }

    return kind;
}

size_t DisplayTree::TextOf(const DisplayNode *row)
{
    size_t length = row->text().size();

    for (const DisplayNode *child = row->m_First; child; child = child->m_Next) {
        /* (not what isn't displayed) */
        length += child->m_Kind == DisplayNode::kElement && !child->m_Style ? 0 : TextOf(child);
    }

    return length;
}

/* The height of a row whose content isn't made, when its style doesn't give it */
void DisplayTree::sizeAway(DisplayNode *row)
{
    YGNodeRef node      = row->m_Canvas->getYogaNode();
    const YGUnit height = YGNodeStyleGetHeight(node).unit;

    row->m_Guessed = height != YGUnitPoint && height != YGUnitPercent
                     && height != YGUnitCalc
                     && std::isnan(YGNodeStyleGetAspectRatio(node));

    if (!row->m_Guessed) {
        return;
    }

    float size = row->m_LastHeight;

    if (std::isnan(size)) {
        size = kFirstGuess;

        for (const LongList &list : m_Longs) {
            if (list.box == row->m_Parent && list.all.count) {
                const auto kind = list.kinds.find(KindOf(row));

                /* (whole : what is scrolled and its height are, a part of a point would be lost each time) */
                size = std::round((kind == list.kinds.end() ? list.all : kind->second).guess(TextOf(row)));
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

void DisplayTree::Stale(DisplayNode *changed)
{
    for (DisplayNode *up = changed; up; up = up->m_Parent) {
        if (up->m_Anchor) {
            if (DisplayTree *tree = up->tree()) {
                for (DisplayNode *box : tree->m_Scrollers) {
                    box->m_Scroll->anchorChanged = box->m_Scroll->anchorChanged || box->m_Scroll->anchor == up;
                }
            }
        }

        if (!up->m_Away) {
            continue;
        }

        up->m_LastHeight = NAN;

        if (DisplayTree *tree = up->m_Guessed ? up->tree() : nullptr) {
            up->m_Dirty = true;
            tree->queue(up);
        }
    }
}

void DisplayTree::forgetRows(DisplayNode *box)
{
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
void DisplayNode::makeNow(bool itself)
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

        for (DisplayNode *up = itself ? this : m_Parent; up; up = up->m_Parent) {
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
                if (known.askedWalk != tree->m_Context->getWalk()) {
                    known.askedWalk = tree->m_Context->getWalk();
                    known.asked     = 0;
                }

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
        tree->layOutAll();
    }
}

void DisplayNode::makeRows()
{
    DisplayTree *tree = this->tree();

    if (!tree || !tree->m_Host || tree->m_Context->isWalking()) {
        return;
    }

    /* Making the rows of a list can find other lists in them */
    for (;;) {
        DisplayNode *list = nullptr;

        for (const DisplayTree::LongList &known : tree->m_Longs) {
            for (DisplayNode *up = known.box; up && !list; up = up->m_Parent) {
                if (up == this) {
                    list = known.box;
                }
            }
        }

        if (!list) {
            return;
        }

        list->m_NoWait = true;
        tree->wakeAll(list);
        tree->flush();
        tree->layOutAll();
    }
}

/* Once the nodes were looked at (flush()) */
void DisplayTree::layOutAll()
{
    CanvasHandler *root = m_Context->getRootHandler();

    root->computeLayoutPositions();

    /* The boxes in its texts, as after the layout of a frame */
    for (int pass = 0; pass < 4 && this->placeAtoms(); pass++) {
        this->flush();
        root->computeLayoutPositions();
    }

    if (m_LaidWalk != m_Context->getWalk()) {
        m_LaidWalk  = m_Context->getWalk();
        m_LaidCount = 0;
    }

    this->holdEnds();
    this->holdAnchors(false);
    m_Context->replace();
    this->requestFrame();
}

/*
    A script that adds lines one at a time, and reads the height after each, would have everything laid out as many
    times : after some of them it reads what the last one gave.
*/
bool DisplayTree::layOut(bool always)
{
    static constexpr int kMostLaid = 8;

    if (!m_Host || !m_Root || m_Context->isWalking()
        || (!always && m_LaidWalk == m_Context->getWalk() && m_LaidCount >= kMostLaid)) {
        return false;
    }

    this->flush();

    if (YGNodeIsDirty(m_Context->getRootHandler()->getYogaNode())) {
        this->layOutAll();
        m_LaidCount++;
    }

    return true;
}

void DisplayNode::sizeNow()
{
    if (DisplayTree *tree = this->tree()) {
        tree->layOut(true);
        this->makeNow();
    }
}

void DisplayNode::placeNow()
{
    if (DisplayTree *tree = this->tree()) {
        tree->layOut(true);
        this->makeNow();
        /* (something can have been scrolled, or moved, since the last frame) */
        tree->m_Context->replace();
    }
}

void DisplayNode::layOutNow(bool position)
{
    DisplayTree *tree = this->tree();

    /* (nothing moves what is at its start) */
    if (tree && !(position && this->scrolls() && m_Canvas->getScrollTop() <= 0)) {
        tree->layOut();
    }

    this->makeNow();

    if (!tree) {
        return;
    }

    if (!position && m_Canvas && tree->m_LaidWalk == tree->m_Context->getWalk() && !tree->m_Context->isWalking()) {
        m_Canvas->measureContent();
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
        bool transformed    = false;

        while (view && !view->isScrollable(true)) {
            offset += Laid(view->getComputedTop());
            transformed = transformed || view->isTransformed();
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

        const float height = Laid(view->getComputedHeight()), top = static_cast<float>(view->getScrollTop()) - offset;
        float from = top - height, to = top + height * 2;

        if (transformed) {
            /* What is seen, where the list is before the transforms (a virtual list moves itself with one) */
            SkMatrix matrix, back;

            for (CanvasHandler *cur = box->m_Canvas; cur != view; cur = cur->getParent()) {
                const float x = Laid(cur->getComputedLeft()), y = Laid(cur->getComputedTop());

                matrix.postTranslate(x, y);

                if (cur->isTransformed()) {
                    matrix.postConcat(cur->transformMatrix(x, y, Laid(cur->getComputedWidth()), Laid(cur->getComputedHeight())));
                }
            }

            if (matrix.invert(&back)) {
                const float left = static_cast<float>(view->getScrollLeft()), start = static_cast<float>(view->getScrollTop());
                const SkRect seen = back.mapRect(SkRect::MakeLTRB(left, start - height, left + Laid(view->getComputedWidth()),
                                                                 start + height * 2));

                from = seen.top();
                to   = seen.bottom();
            }
        }

        auto at = [&](float y) {
            return static_cast<size_t>(std::partition_point(items.begin(), items.begin() + count,
                                                            [&](const DisplayItem *item) { return bottomOf(item) <= y; })
                                       - items.begin());
        };
        bool changed = false;
        const float width = Laid(box->m_Canvas->getComputedWidth());

        if (width != list.width) {
            /* The heights that are known are the ones of another width */
            if (!std::isnan(list.width)) {
                list.all = {};
                list.kinds.clear();

                for (size_t k = 0; k < count; k++) {
                    DisplayNode *row = items[k]->m_IsRun ? nullptr : static_cast<DisplayNode *>(items[k]);

                    if (row) {
                        row->m_LastHeight = NAN;
                        row->m_Fresh      = !row->m_Away && MayWait(row)
                                       && YGNodeStyleGetHeight(row->m_Canvas->getYogaNode()).unit == YGUnitAuto;
                    }
                }
            }

            list.width = width;
        }

        for (size_t k = at(from); k < count && topOf(items[k]) < to; k++) {
            DisplayNode *row = items[k]->m_IsRun ? nullptr : static_cast<DisplayNode *>(items[k]);

            if (!row) {
                continue;
            }

            if (row->m_Fresh) {
                row->m_Fresh = false;

                /* (once each) */
                if (std::isnan(row->m_LastHeight)) {
                    const double high = Laid(row->m_Canvas->getComputedHeight()), text = static_cast<double>(TextOf(row));

                    list.all.add(high, text);

                    /* (rows that are all different have the average of all) */
                    const uint64_t kind = KindOf(row);

                    if (list.kinds.size() < kMostKinds || list.kinds.count(kind)) {
                        list.kinds[kind].add(high, text);
                    }
                }
            }
        }

        /*
            The rows that were made say what the others are taken for : again once twice as many of a kind were,
            so that a long list isn't gone through each time
        */
        std::unordered_set<uint64_t> better;
        auto grew = [](LongList::Measured &measured) {
            if (!measured.count || measured.count < measured.used * 2) {
                return false;
            }

            measured.used = measured.count;

            return true;
        };
        const bool others = grew(list.all);

        for (auto &kind : list.kinds) {
            if (grew(kind.second)) {
                better.insert(kind.first);
            }
        }

        if (others || !better.empty()) {
            for (size_t k = 0; k < count; k++) {
                DisplayNode *row = items[k]->m_IsRun ? nullptr : static_cast<DisplayNode *>(items[k]);

                if (!row || !row->m_Away || !row->m_Guessed || !std::isnan(row->m_LastHeight)) {
                    continue;
                }

                const uint64_t kind = KindOf(row);

                if (better.count(kind) || (others && !list.kinds.count(kind))) {
                    changed      = true;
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
            changed = true;

            for (size_t k = at(from); k < count && topOf(items[k]) < to; k++) {
                DisplayNode *row = items[k]->m_IsRun ? nullptr : static_cast<DisplayNode *>(items[k]);

                if (row && row->m_Away) {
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

            for (DisplayNode *scroller : m_Scrollers) {
                if (scroller->m_Canvas == view) {
                    scroller->m_Scroll->endWalk = scroller->m_Scroll->targetWalk = m_Context->getWalk() + 1;
                }
            }
        }
    }

    return again;
}

} // namespace Graphics
} // namespace Nidium
