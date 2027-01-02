/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/DisplayTree.h"

#include <algorithm>
#include <cmath>
#include <string.h>

#include "Binding/NativeProfile.h"
#include "Binding/StyloLibrary.h"
#include "Frontend/Context.h"
#include "Core/Utils.h"
#include "Graphics/BoxContext.h"
#include "Graphics/CanvasHandler.h"
#include "Graphics/ComputedDisplayStyle.h"
#include "Graphics/EffectLibrary.h"
#include "Graphics/FontFaces.h"
#include "Graphics/NodeMemory.h"
#include "Interface/SystemInterface.h"
#include "Interface/UIInterface.h"

using namespace skia::textlayout;

namespace Nidium {
namespace Graphics {

namespace Stylo = Binding::Stylo;

// {{{ DisplayStyle
DisplayLayouts::~DisplayLayouts()
{
    for (YGNodeRef node : m_Nodes) {
        if (node) {
            YGNodeFree(node);
        }
    }
}

YGNodeConstRef DisplayLayouts::node(int item, bool replaced) const
{
    /* Without a way to make them, a replaced element has the layouts of any other */
    const int slot = replaced && make ? item + 3 : item;

    if (!m_Made[slot]) {
        m_Made[slot] = true;

        if (make) {
            m_Nodes[slot] = make(item, replaced, &m_Lengths);
        }
    }

    return m_Nodes[slot];
}

void DisplayLayouts::set(int item, YGNodeRef node)
{
    if (m_Nodes[item]) {
        YGNodeFree(m_Nodes[item]);
    }

    m_Nodes[item] = node;
    m_Made[item]  = true;
}

DisplayStyle::DisplayStyle()
    : text(Paragraph::DefaultStyle()), m_Variants(std::make_shared<std::vector<Variant>>())
{
}

void DisplayStyle::shareText(const DisplayStyle &other)
{
    text      = other.text;
    hidden    = other.hidden;
    lines     = other.lines;
    shift     = other.shift;
    align     = other.align;
    rtl       = other.rtl;
    wrap      = other.wrap;
    words      = other.words;
    keepsWords = other.keepsWords;
    maxLines  = other.maxLines;
    collapse  = other.collapse;
    newlines  = other.newlines;
    nowrap    = other.nowrap;
    transform = other.transform;
    atomAlign = other.atomAlign;
    m_Variants = other.m_Variants;
}

std::shared_ptr<const TextStyle> DisplayStyle::textStyle(const Lines &asked, bool span, float opacity) const
{
    const Lines drawn    = hidden ? Lines() : asked;
    const uint32_t behind = span && !hidden ? background : 0;

    for (const Variant &variant : *m_Variants) {
        if (variant.span == span && variant.background == behind && variant.opacity == opacity && variant.lines == drawn) {
            return variant.style;
        }
    }

    auto style = std::make_shared<TextStyle>(text);

    if (drawn.lines != 0) {
        style->setDecoration(static_cast<TextDecoration>(drawn.lines & 7));
        style->setDecorationColor(drawn.color);
        style->setDecorationMode(TextDecorationMode::kThrough);
        style->setDecorationStyle(drawn.kind);
    }

    if (SkColorGetA(behind) != 0) {
        SkPaint paint;

        paint.setColor(behind);
        style->setBackgroundPaint(paint);
    }

    if (span && shift != 0) {
        style->setBaselineShift(shift);
    }

    if (opacity < 1) {
        auto fade = [opacity](SkColor color) {
            return SkColorSetA(color, static_cast<U8CPU>(std::lround(SkColorGetA(color) * std::max(opacity, 0.f))));
        };

        style->setColor(fade(style->getColor()));
        style->setDecorationColor(fade(style->getDecorationColor()));

        if (style->hasBackground()) {
            SkPaint paint = style->getBackground();

            paint.setColor(fade(paint.getColor()));
            style->setBackgroundPaint(paint);
        }

        const std::vector<TextShadow> shadows = style->getShadows();

        style->resetShadows();

        for (TextShadow shadow : shadows) {
            shadow.fColor = fade(shadow.fColor);
            style->addShadow(shadow);
        }
    }

    if (m_Variants->size() >= kMostVariants) {
        m_Variants->erase(m_Variants->begin());
    }

    m_Variants->push_back({ drawn, span, behind, opacity, style });

    return style;
}

std::shared_ptr<const BoxStyle> DisplayStyle::bareBox() const
{
    if (!m_HasBare) {
        m_HasBare = true;

        if (box && (box->hasBorders() || box->outlineWidth > 0 || !box->shadows.empty() || box->effect)) {
            auto bare = std::make_shared<BoxStyle>(*box);

            bare->background = 0;
            bare->layers     = nullptr;
            bare->pictures   = false;
            m_Bare           = std::move(bare);
        }
    }

    return m_Bare;
}

DisplayStyle::Lines DisplayStyle::Merge(const Lines &outer, const Lines &own)
{
    if (own.lines == 0 || outer.lines == 0) {
        return own.lines == 0 ? outer : own;
    }

    Lines both = own;

    both.lines |= outer.lines;

    return both;
}
// }}}

// {{{ Items, runs
template <typename T>
static void Erase(std::vector<T *> &list, T *item)
{
    list.erase(std::remove(list.begin(), list.end(), item), list.end());
}

DisplayItem::~DisplayItem()
{
    if (m_Holder) {
        Erase(m_Holder->m_Children, this);
    }

    for (DisplayItem *child : m_Children) {
        if (child->m_Holder == this) {
            child->m_Holder = nullptr;
        }
    }
}

/* What a paragraph is given, in order */
struct DisplayOp
{
    enum Kind : uint8_t
    {
        /* A style for what follows, until kPop */
        kPush,
        kPop,
        kText,
        /* The place of a box */
        kAtom
    } kind;

    /* Kept : the style of the element it comes from can be gone when it's compared */
    std::shared_ptr<const TextStyle> style;
    DisplayNode *atom = nullptr;
    std::u16string text;

    /* The same text styles, whatever objects they are : a box that is only painted another way keeps its paragraph */
    static bool SameStyle(const std::shared_ptr<const TextStyle> &a, const std::shared_ptr<const TextStyle> &b)
    {
        return a == b || (a && b && a->equals(*b));
    }

    bool operator==(const DisplayOp &other) const
    {
        return kind == other.kind && atom == other.atom && text == other.text && SameStyle(style, other.style);
    }
};

/* The text and the inline boxes a box has between two blocks : one paragraph */
struct DisplayRun : DisplayItem
{
    struct Span
    {
        DisplayNode *node;
        /* The offsets of its text in the paragraph */
        size_t start, end;
    };

    explicit DisplayRun(DisplayNode *owner) : m_Owner(owner)
    {
        m_IsRun = true;
        NodeMemory::Add(NodeMemory::kText);
    }

    ~DisplayRun() override
    {
        NodeMemory::Add(-NodeMemory::kText);

        if (m_AtomicIn) {
            m_AtomicIn->runIsGone(this);
        }

        this->setParts({}, {});
        this->releaseCanvases();
    }

    /* m_Canvas is what is in the canvas of the owner, m_Leaf the canvas of the text : the same one without atoms */
    void releaseCanvases()
    {
        if (!m_Self) {
            if (m_Canvas != m_Leaf) {
                delete m_Leaf;
            }

            delete m_Canvas;
        }

        m_Canvas = m_Leaf = nullptr;
    }

    /* Its spans (the ones inside first) and its atoms : each knows it's a part of this run */
    void setParts(std::vector<Span> spans, std::vector<DisplayNode *> atoms)
    {
        for (const Span &span : m_Spans) {
            if (span.node->m_PartOf == this) {
                span.node->m_PartOf = nullptr;
            }
        }

        for (DisplayNode *atom : m_Atoms) {
            if (atom->m_PartOf == this) {
                atom->m_PartOf = nullptr;
            }
        }

        /*
            One that comes from another run is gone for that one, which may not be looked at again (its box is out
            of the tree) : a node only knows the run it's in, so it's the one that would hear of its end
        */
        auto taken = [](DisplayNode *node) {
            if (node->m_PartOf) {
                node->m_PartOf->forget(node);
                node->m_PartOf = nullptr;
            }
        };

        for (const Span &span : spans) {
            taken(span.node);
        }

        for (DisplayNode *atom : atoms) {
            taken(atom);
        }

        m_Spans = std::move(spans);
        m_Atoms = std::move(atoms);

        for (const Span &span : m_Spans) {
            span.node->m_PartOf = this;
        }

        for (DisplayNode *atom : m_Atoms) {
            atom->m_PartOf = this;
        }
    }

    /* A node that was a part of it is gone */
    void forget(DisplayNode *node)
    {
        m_Spans.erase(std::remove_if(m_Spans.begin(), m_Spans.end(),
                                     [node](const Span &span) { return span.node == node; }),
                      m_Spans.end());
        Erase(m_Atoms, node);

        for (DisplayOp &op : m_Ops) {
            if (op.atom == node) {
                /* Made again the next time its owner is looked at */
                op.atom  = nullptr;
                m_HasOps = false;
            }
        }
    }

    DisplayNode *m_Owner;
    std::shared_ptr<Paragraph> m_Paragraph = std::make_shared<Paragraph>();
    CanvasHandler *m_Leaf = nullptr;
    /* The canvas of the owner is both */
    bool m_Self = false;

    /* What the paragraph was made of */
    std::vector<DisplayOp> m_Ops;
    bool m_HasOps           = false;
    std::shared_ptr<const TextStyle> m_Base;
    TextAlign m_Align       = TextAlign::kLeft;
    bool m_Rtl = false, m_Wrap = true;
    WordBreaking m_Words = WordBreaking::kOverflow;
    bool m_KeepsWords    = true;
    uint32_t m_MaxLines = 0;

    std::vector<Span> m_Spans;
    std::vector<DisplayNode *> m_Atoms;

    /* The paragraph was made again ; what the atoms were placed for */
    bool m_Changed    = false;
    int64_t m_Revision = -1;
    int m_Shrink       = -1;
    DisplayTree *m_AtomicIn = nullptr;
};

/* What collect() fills : the items of a box, and the run that is being collected */
struct DisplayPen
{
    DisplayNode *box;
    bool flex;
    /* The paragraphs of the box break their lines */
    bool wrap;
    std::vector<DisplayItem *> list;
    size_t runs = 0;

    std::vector<DisplayOp> ops;
    std::vector<DisplayRun::Span> spans;
    std::vector<DisplayNode *> atoms;
    /* The boxes that are out of the flow, which go after the run */
    std::vector<DisplayNode *> out;
    size_t length = 0;
    /* The one of the spans that are open */
    float opacity = 1;
    /* What the text ends with : 0 the start of a line, 1 something, 2 a space */
    int last     = 0;
    bool content = false;
    /* The op of the last text, and the one that ends with a line feed */
    int trim = -1, newline = -1;
};
// }}}

// {{{ DisplayNode
DisplayNode::DisplayNode(Kind kind) : m_Kind(kind)
{
    NodeMemory::Add(NodeMemory::kNode);
}

DisplayNode::~DisplayNode()
{
    NodeMemory::Add(-NodeMemory::kNode);

    if (m_Tree) {
        m_Tree->rootIsGone();
    }

    this->unlink();

    while (m_First) {
        m_First->unlink();
    }

    if (m_Owner) {
        m_Owner->styleGone(this);
    }

    if (m_PartOf) {
        m_PartOf->forget(this);
    }

    DisplayTree::KeepScroll(this);
    m_Own = nullptr;
    m_Runs.clear();

    /* The canvas of the root is the one the tree was given, and a foreign one is the one of who gave it */
    if (m_Foreign) {
        if (m_Canvas) {
            m_Canvas->setDisplayNode(nullptr);
        }
    } else if (!m_Tree) {
        delete m_Canvas;
    }
}

/* What the canvas of the box has goes out of it : put back when the box is looked at again */
void DisplayTree::EmptyBox(DisplayNode *box)
{
    DisplayRun *own = box->m_Own;
    auto &runs      = box->m_Runs;

    box->m_Own = nullptr;

    if (own) {
        if (box->canvas()) {
            box->canvas()->setMeasure(nullptr);
        }

        own->m_Self   = false;
        own->m_Canvas = own->m_Leaf = nullptr;
        own->m_Shrink  = -1;
        own->m_Changed = true;
    }

    for (auto &run : runs) {
        for (DisplayItem *child : std::vector<DisplayItem *>(run->m_Children)) {
            DisplayTree::Detach(child);
        }

        if (run->m_Canvas) {
            DisplayTree::Detach(run.get());
        }
    }

    for (DisplayItem *child : std::vector<DisplayItem *>(box->m_Children)) {
        DisplayTree::Detach(child);
    }

    box->m_Children.clear();
}

void DisplayNode::setCanvas(CanvasHandler *canvas)
{
    if (m_Kind != kElement || m_Tree || (canvas == m_Canvas && m_Foreign == (canvas != nullptr))
        || (!canvas && !m_Foreign)) {
        return;
    }

    DisplayTree::EmptyBox(this);
    DisplayTree::KeepScroll(this);
    DisplayTree::Detach(this);

    if (m_Foreign) {
        if (m_Canvas) {
            m_Canvas->setDisplayNode(nullptr);
        }
    } else {
        delete m_Canvas;
    }

    m_Canvas  = canvas;
    m_Foreign = canvas != nullptr;

    if (canvas) {
        canvas->setDisplayNode(this);
        canvas->setPropOpacity(m_Opacity);
        this->applyTransform();
        DisplayTree::Styles(this);
        DisplayTree::Paints(this);
    }

    m_Dirty        = true;
    m_NeedSync     = true;
    m_LayoutParent = nullptr;
    m_ItemOf       = -1;

    if (m_Parent) {
        DisplayTree::Restructure(m_Parent);
    }

    DisplayTree::Restructure(this);
}

void DisplayNode::canvasIsGone()
{
    DisplayTree::KeepScroll(this);

    /* Its canvases were taken out of the one that goes, by it */
    for (DisplayItem *child : m_Children) {
        if (child->m_Holder == this) {
            child->m_Holder = nullptr;
        }
    }

    m_Children.clear();

    if (m_Holder) {
        Erase(m_Holder->m_Children, static_cast<DisplayItem *>(this));
        m_Holder = nullptr;
    }

    m_Canvas   = nullptr;
    m_Foreign  = false;
    m_NeedSync = true;
    m_Dirty    = true;
}

void DisplayNode::setIntrinsicSize(float width, float height, bool ratio)
{
    if (m_HasIntrinsic && m_IntrinsicWidth == width && m_IntrinsicHeight == height && m_KeepsRatio == ratio) {
        return;
    }

    m_HasIntrinsic    = true;
    m_IntrinsicWidth  = width;
    m_IntrinsicHeight = height;
    m_KeepsRatio      = ratio;
    m_Dirty           = true;

    if (DisplayTree *tree = this->tree()) {
        tree->queue(this);
    }
}

void DisplayNode::clearIntrinsicSize()
{
    if (m_HasIntrinsic) {
        m_HasIntrinsic = false;
        m_Dirty        = true;

        if (DisplayTree *tree = this->tree()) {
            tree->queue(this);
        }
    }
}

void DisplayNode::setImage(std::shared_ptr<const BoxImage> image)
{
    if (m_Kind != kElement || m_Tree
        || (image ? m_Image && m_Image->image == image->image && m_Image->picture == image->picture : !m_Image)) {
        return;
    }

    m_Image = std::move(image);
    DisplayTree::Paints(this);
}

std::shared_ptr<const BoxStyle> DisplayNode::boxStyle() const
{
    return !m_Style ? nullptr : m_NoBackground ? m_Style->bareBox() : m_Style->box;
}

void DisplayNode::paintBox(SkiaContext *skia) const
{
    const std::shared_ptr<const BoxStyle> style = this->boxStyle();

    if (style && m_Canvas) {
        const CanvasHandler::Insets insets = m_Canvas->getInsets();
        const float inside[4]              = { insets.top, insets.right, insets.bottom, insets.left };

        skia->save();
        BoxContext::PaintStyle(skia, *style, m_Canvas->getComputedWidth(), m_Canvas->getComputedHeight(), inside);
        skia->restore();
    }
}

void DisplayNode::paintContent(SkiaContext *skia, std::shared_ptr<const BoxImage> image) const
{
    if (m_Style && !m_Style->hidden && m_Canvas) {
        const CanvasHandler::Insets insets = m_Canvas->getInsets();
        const float inside[4]              = { insets.top, insets.right, insets.bottom, insets.left };
        BoxContent content                 = m_Style->content;

        content.image = std::move(image);
        content.paint(skia, m_Canvas->getComputedWidth(), m_Canvas->getComputedHeight(), inside);
    }
}

bool DisplayNode::hasBackground() const
{
    return m_Style && m_Style->box && (SkColorGetA(m_Style->box->background) != 0 || m_Style->box->layers);
}

void DisplayNode::paintBackground(SkiaContext *skia, float width, float height) const
{
    if (this->hasBackground()) {
        const float none[4] = { 0, 0, 0, 0 };
        BoxStyle style;

        style.background = m_Style->box->background;
        style.layers     = m_Style->box->layers;

        skia->save();
        BoxContext::PaintStyle(skia, style, width, height, none);
        skia->restore();

        /* It's the one of the window */
        if (const DisplayTree *tree = this->tree()) {
            tree->m_Context->setWindowBackground(style.mainColor());
        }
    }
}

DisplayTree *DisplayNode::tree() const
{
    const DisplayNode *node = this;

    while (node->m_Parent) {
        node = node->m_Parent;
    }

    return node->m_Tree;
}

void DisplayNode::unlink()
{
    if (!m_Parent) {
        return;
    }

    if (DisplayTree *tree = this->tree()) {
        tree->detached(this);
    }

    if (m_Owner) {
        m_Owner->styleUnlinked(this);
    }

    DisplayTree::ForgetLayoutParent(this);

    DisplayNode *parent = m_Parent;

    if (m_Prev) {
        m_Prev->m_Next = m_Next;
    } else {
        m_Parent->m_First = m_Next;
    }

    if (m_Next) {
        m_Next->m_Prev = m_Prev;
    } else {
        m_Parent->m_Last = m_Prev;
    }

    m_Parent = m_Prev = m_Next = nullptr;

    if (m_Kind == kText && !m_Text.empty()) {
        DisplayTree::UpdateHasText(parent);
    }
}

void DisplayNode::remove()
{
    DisplayNode *parent = m_Parent;

    if (!parent) {
        return;
    }

    /* Kept with what it has : a node that is moved comes back */
    if (m_Canvas) {
        DisplayTree::Detach(this);
    }

    this->unlink();

    DisplayTree::Stale(parent);
    DisplayTree::Restructure(parent);
}

bool DisplayNode::insertBefore(DisplayNode *child, DisplayNode *ref)
{
    if (!child || m_Kind != kElement || child->m_Tree || (ref && ref->m_Parent != this)) {
        return false;
    }

    for (DisplayNode *node = this; node; node = node->m_Parent) {
        if (node == child) {
            return false;
        }
    }

    if (ref == child) {
        return true;
    }

    child->remove();

    child->m_Parent = this;
    child->m_Next   = ref;
    child->m_Prev   = ref ? ref->m_Prev : m_Last;

    if (child->m_Prev) {
        child->m_Prev->m_Next = child;
    } else {
        m_First = child;
    }

    if (ref) {
        ref->m_Prev = child;
    } else {
        m_Last = child;
    }

    if (DisplayTree *tree = this->tree()) {
        tree->attached(child);
    }

    if (child->m_Owner) {
        child->m_Owner->styleLinked(child);
    } else if (child->m_Kind == kText && !child->m_Text.empty()) {
        DisplayTree::UpdateHasText(this);
    }

    DisplayTree::Restructure(this);

    return true;
}

void DisplayNode::setText(std::u16string text)
{
    if (m_Kind != kText || text == m_Text) {
        return;
    }

    const bool was = !m_Text.empty();

    m_Text = std::move(text);

    if (m_Parent) {
        if (was != !m_Text.empty()) {
            DisplayTree::UpdateHasText(m_Parent);
        }

        DisplayTree::Stale(m_Parent);
        DisplayTree::Restructure(m_Parent);
    }
}

void DisplayNode::setLineBreak(bool lineBreak)
{
    if (lineBreak == m_LineBreak) {
        return;
    }

    m_LineBreak = lineBreak;

    if (m_Style) {
        this->applyStyle();
    }

    if (m_Parent) {
        DisplayTree::Restructure(m_Parent);
    }
}

void DisplayNode::setLeaf(bool leaf)
{
    if (leaf == m_Leaf) {
        return;
    }

    m_Leaf = leaf;

    if (m_Style) {
        this->applyStyle();
    }

    DisplayTree::Restructure(m_Parent ? m_Parent : this);
    DisplayTree::Restructure(this);
}

void DisplayNode::setNoBackground(bool none)
{
    if (none != m_NoBackground) {
        m_NoBackground = none;
        DisplayTree::Paints(this);

        /* The one of the window was this one : white, until another one is painted (paintBackground()) */
        if (DisplayTree *tree = none ? nullptr : this->tree()) {
            tree->m_Context->setWindowBackground(0xFFFFFFFF);
        }
    }
}

void DisplayNode::applyStyle()
{
    const DisplayStyle &style = *m_Style;

    m_InlineLevel = style.isInlineLevel();
    m_OutOfFlow   = style.outOfFlow;
    m_Inline      = style.display == DisplayStyle::kInline && !m_LineBreak && !m_Leaf && !m_OutOfFlow && style.plain;
    m_Mode        = style.isFlex() ? DisplayStyle::kInFlex : DisplayStyle::kInBlock;

    if (!m_Inline) {
        m_Span = false;
    }
}

void DisplayNode::applyTransform()
{
    if (!m_Canvas) {
        return;
    }

    const StyleTransform matrix = m_Moving ? *m_Moving : m_Style ? m_Style->matrix : StyleTransform();
    CanvasTransform transform   = m_Canvas->getTransform();
    YGNodeRef node              = m_Canvas->getYogaNode();

    transform.style = matrix;
    m_Canvas->setTransform(transform);

    /* will-change says it as the transform does */
    const bool contains = matrix.set || (m_Style && m_Style->kept);

    if (YGNodeGetAlwaysFormsContainingBlock(node) != contains) {
        const YGPositionType position = YGNodeStyleGetPositionType(node);

        YGNodeSetAlwaysFormsContainingBlock(node, contains);

        if (position == YGPositionTypeStatic) {
            /* What is absolute in it is placed from another box : Yoga only lays out again for another style */
            YGNodeStyleSetPositionType(node, YGPositionTypeRelative);
            YGNodeStyleSetPositionType(node, position);
        }
    }
}

void DisplayNode::applyOpacity(float opacity)
{
    if (opacity != m_Opacity) {
        m_Opacity = opacity;

        if (m_Canvas) {
            m_Canvas->setPropOpacity(m_Opacity);
        }
    }
}

void DisplayNode::setStyle(std::shared_ptr<const DisplayStyle> style, bool told)
{
    if (m_Kind != kElement || m_Tree || style == m_Style) {
        return;
    }

    const std::shared_ptr<const DisplayStyle> old = std::move(m_Style);
    const bool wasInlineLevel = m_InlineLevel, wasOutOfFlow = m_OutOfFlow, wasInline = m_Inline;

    m_Style = std::move(style);

    if (!m_Style) {
        DisplayTree::Drop(this);

        if (m_Parent) {
            DisplayTree::Stale(m_Parent);
            DisplayTree::Restructure(m_Parent);
        }

        return;
    }

    const DisplayStyle &now = *m_Style;

    if (told) {
        m_StyleSerial++;
    }

    /*
        What is another one : a style that only moves a box, or only paints it another way (what an
        animation gives at each frame), isn't looked at as a whole
    */
    const bool kind = !old || old->display != now.display || old->outOfFlow != now.outOfFlow || old->plain != now.plain
                      || old->ownsText != now.ownsText || old->row != now.row;
    const bool text   = !old || !old->sameText(now);
    const bool behind = !old || old->background != now.background || old->opacity != now.opacity;
    const bool layout = !old || old->layouts != now.layouts || old->scrollX != now.scrollX
                        || old->scrollY != now.scrollY || old->overscrollX != now.overscrollX
                        || old->overscrollY != now.overscrollY;
    const bool placed = !old || old->atomAlign != now.atomAlign;

    this->applyStyle();

    if (kind || layout) {
        m_Dirty = true;
    }

    if (kind || layout || text) {
        DisplayTree::Stale(this);
    }

    /* What is in the text of its parent, or was, changes that text */
    if (m_Parent) {
        const bool inlines = m_InlineLevel || wasInlineLevel;

        if (!old || old->order != now.order || wasOutOfFlow != m_OutOfFlow
            || wasInlineLevel != m_InlineLevel || wasInline != m_Inline
            || (inlines && (kind || text || placed)) || ((m_Inline || m_Span) && behind)) {
            if (placed && m_PartOf) {
                /* The place its text keeps for it is another one */
                m_PartOf->m_HasOps = false;
            }

            DisplayTree::Restructure(m_Parent);
        }
    }

    if (!m_Moving) {
        this->applyOpacity(now.opacity);
    }

    /* (what a <canvas> shows is cut by corners its box may not paint) */
    const bool corners
        = m_Foreign && (!old || old->content.corners != now.content.corners);

    if (!old || old->box != now.box || corners
        || (m_Image && (old->hidden != now.hidden || !old->content.samePlace(now.content)))) {
        DisplayTree::Paints(this);
    }

    if (old ? old->matrix != now.matrix || old->kept != now.kept
            : now.matrix.set || now.kept) {
        this->applyTransform();
    }

    if (m_Away && (now.whole || !now.matrix.isIdentity())) {
        DisplayTree::Wake(this);
    }

    if (!old || old->drag != now.drag || old->pointer != now.pointer
        || old->kept != now.kept) {
        DisplayTree::Styles(this);
    }

    DisplayTree *tree = nullptr;
    /* Whose box isn't all the tree's : who made the node is told */
    const bool reported = told && (m_Foreign || m_Told);

    /* The style of its text may be another one */
    if (kind || text) {
        m_NeedSync = true;
        tree       = this->tree();
    } else if (m_Dirty || reported) {
        tree = this->tree();
    }

    if (tree) {
        if (m_NeedSync || m_Dirty) {
            tree->queue(this);
        }

        if (reported) {
            tree->report(this);
        }
    }
}

CanvasHandler *DisplayNode::shownIn() const
{
    return m_Canvas ? m_Canvas : m_Span && m_PartOf ? m_PartOf->m_Leaf : nullptr;
}

bool DisplayNode::bounds(float *left, float *top, float *width, float *height)
{
    SkRect rect;

    if (!this->area(&rect)) {
        return false;
    }

    CanvasHandler *canvas = this->shownIn();

    *left   = canvas->getPropLeftAbsolute() + rect.left();
    *top    = canvas->getPropTopAbsolute() + rect.top();
    *width  = rect.width();
    *height = rect.height();

    return !std::isnan(*left);
}

bool DisplayNode::offset(const DisplayNode *from, SkRect *rect)
{
    if (!this->area(rect)) {
        return false;
    }

    const CanvasHandler *host = this->tree()->m_Host, *until = from && from->m_Canvas ? from->m_Canvas : host;
    float left = 0, top = 0;

    for (const CanvasHandler *canvas = this->shownIn(); canvas != until; canvas = canvas->getParent()) {
        if (!canvas || canvas == host) {
            /* It isn't in |from| */
            until = host;
            break;
        }

        left += canvas->getComputedLeft();
        top += canvas->getComputedTop();
    }

    if (until && until != host) {
        left -= YGNodeLayoutGetBorder(until->getYogaNode(), YGEdgeLeft);
        top -= YGNodeLayoutGetBorder(until->getYogaNode(), YGEdgeTop);
    }

    rect->offset(left, top);

    return !std::isnan(left) && !std::isnan(top);
}

/* The text of |run| with the lines it has in its box : it may have been measured at another width since it was drawn */
static skia::textlayout::Paragraph *TextInBox(DisplayRun *run)
{
    float width = Laid(run->m_Leaf->getComputedWidth());

    if (run->m_Self) {
        const CanvasHandler::Insets insets = run->m_Leaf->getInsets();

        width -= insets.left + insets.right;
    }

    run->m_Paragraph->layout(std::max(width, 0.f));

    return run->m_Paragraph->get();
}

bool DisplayNode::area(SkRect *rect)
{
    DisplayTree *tree = this->tree();

    if (!tree || !tree->displayed(this)) {
        return false;
    }

    if (m_Canvas) {
        *rect = SkRect::MakeWH(m_Canvas->getComputedWidth(), m_Canvas->getComputedHeight());

        return !std::isnan(rect->width()) && !std::isnan(rect->height());
    }

    DisplayRun *run = m_Span ? m_PartOf : nullptr;

    if (!run || !run->m_Leaf) {
        return false;
    }

    skia::textlayout::Paragraph *paragraph = TextInBox(run);
    SkRect all                             = SkRect::MakeEmpty();

    for (const DisplayRun::Span &span : run->m_Spans) {
        if (span.node == this && paragraph && span.start < span.end) {
            for (const TextBox &box : paragraph->getRectsForRange(span.start, span.end, RectHeightStyle::kMax,
                                                                 RectWidthStyle::kTight)) {
                all.join(box.rect);
            }
        }
    }

    float insetLeft = 0, insetTop = 0;

    if (run->m_Self) {
        const CanvasHandler::Insets insets = run->m_Leaf->getInsets();

        insetLeft = insets.left;
        insetTop  = insets.top;
    }

    *rect = all.makeOffset(insetLeft, insetTop);

    return true;
}

std::vector<DisplayNode::RunInfo> DisplayNode::runs()
{
    std::vector<RunInfo> out;
    DisplayTree *tree = this->tree();

    if (!tree || !tree->displayed(this)) {
        return out;
    }

    for (const std::unique_ptr<DisplayRun> &run : m_Runs) {
        skia::textlayout::Paragraph *paragraph = run->m_Paragraph ? run->m_Paragraph->get() : nullptr;

        if (!run->m_Leaf || !paragraph) {
            continue;
        }

        RunInfo info;

        info.left       = run->m_Leaf->getPropLeftAbsolute();
        info.top        = run->m_Leaf->getPropTopAbsolute();
        info.width      = run->m_Leaf->getComputedWidth();
        info.height     = run->m_Leaf->getComputedHeight();
        info.textLeft   = info.left;
        info.textTop    = info.top;
        info.textHeight = paragraph->getHeight();
        info.lines      = paragraph->lineNumber();
        info.truncated  = paragraph->didExceedMaxLines();

        if (run->m_Self) {
            const CanvasHandler::Insets insets = run->m_Leaf->getInsets();

            info.textLeft += insets.left;
            info.textTop += insets.top;
        }

        for (const TextBox &box : paragraph->getRectsForPlaceholders()) {
            info.placeholders.insert(info.placeholders.end(),
                                     { box.rect.left(), box.rect.top(), box.rect.width(), box.rect.height() });
        }

        out.push_back(std::move(info));
    }

    return out;
}
// }}}

// {{{ DisplayTree : styles
static const uint32_t kNoStyleIndex = UINT32_MAX;

/* The document of the style engine that has the elements of the tree, and the styles it computed for them */
struct DisplayTree::Styler
{
    struct Entry
    {
        /* Null for a style that isn't displayed */
        std::shared_ptr<const DisplayStyle> style;
        /* What it was made of : the next style of an element is compared with it */
        std::shared_ptr<const ComputedValues> values;
        /* The nodes that have it */
        uint32_t refs = 0;
    };

    /* Every bit : each property, whatever its struct */
    static constexpr uint32_t kEveryStruct = UINT32_MAX;
    /* The struct of a property the host doesn't know the struct of : always read */
    static constexpr uint32_t kUnknownStruct = 1u << 31;
    /* Where the transforms and the opacity are */
    static constexpr uint32_t kDrawStructs = 1u << 2 | 1u << 5;
    /* The margins, and what sizes and places a box : nothing of what is drawn in it (object-fit has its own bit) */
    static constexpr uint32_t kPlaceStructs = 1u << 13 | 1u << 16;

    /*
        Reads the computed values of an element whose struct is in |structs| into |values|, which has the
        ones of the style |key| (0 : nothing yet). Returns the parts (ComputedValues::Part) of the ones that
        are others than what |values| had.
    */
    uint32_t read(uint32_t index, uint32_t structs, uint64_t key, ComputedValues *values) const
    {
        /* The host says how long the values are, and writes them when they fit : a long one is asked again */
        char buffer[4096];
        std::string longer;
        size_t length  = Stylo::computedList(document, index, structs, key, buffer, sizeof(buffer));
        const char *at = buffer;

        if (length > sizeof(buffer)) {
            longer.resize(length);
            length = Stylo::computedList(document, index, structs, key, longer.data(), longer.size());
            length = length > longer.size() ? 0 : length;
            at     = longer.data();
        }

        const char *end  = at + length;
        uint32_t changed = 0;
        float drawn[16];

        if ((structs & kDrawStructs) && Stylo::drawn(document, index, drawn)) {
            const StyleTransform matrix = StyleTransform::From(drawn);

            if (values->opacity != drawn[15] || !(values->matrix == matrix)) {
                values->opacity = drawn[15];
                values->matrix  = matrix;
                changed |= ComputedValues::kDrawPart;
            }
        }

        for (int property = 0; property < ComputedValues::kCount && at < end; property++) {
            if (structs != kEveryStruct && (bits[property] & structs) == 0) {
                continue;
            }

            const char *stop = static_cast<const char *>(memchr(at, 0x1F, end - at));

            if (!stop) {
                break;
            }

            if (stop == at + 1 && *at == 0x1E) {
                /* The one |values| has */
                at = stop + 1;
                continue;
            }

            std::string &value = values->value[property];

            if (value.size() != static_cast<size_t>(stop - at) || memcmp(value.data(), at, stop - at) != 0) {
                value.assign(at, stop - at);
                changed |= ComputedValues::Parts(property);
            }

            at = stop + 1;
        }

        return changed;
    }

    ~Styler()
    {
        Stylo::free(document);
    }

    /* What the host writes in a buffer it's given, whatever its length : it's asked again when it doesn't fit */
    template <typename Ask>
    static std::string Text(Ask ask)
    {
        char buffer[512];
        const size_t length = ask(buffer, sizeof(buffer));

        if (length <= sizeof(buffer)) {
            return std::string(buffer, length);
        }

        /* A long one (a picture in a URL) : asked again with the room it takes */
        std::string value(length, '\0');

        value.resize(std::min(ask(value.data(), value.size()), value.size()));

        return value;
    }

    std::string computed(uint32_t index, const std::string &property, const std::string &pseudo, bool displayed) const
    {
        return Text([&](char *out, size_t capacity) {
            return pseudo.empty()
                       ? Stylo::computed(document, index, property.data(), property.length(), displayed, out, capacity)
                       : Stylo::computedPseudo(document, index, pseudo.data(), pseudo.length(), property.data(),
                                                 property.length(), displayed, out, capacity);
        });
    }

    /*
        A style that was read and has most in common with the one of an element that had none : the last one read for the same
        rules, or the last one. 0 when there is none anymore. |key| is the one of the element, for the next one.
    */
    uint64_t alike(uint32_t index, uint64_t key)
    {
        if (byRules.size() > 4096) {
            byRules.clear();
        }

        uint64_t &same        = byRules[Stylo::rulesKey(document, index)];
        const uint64_t last   = std::exchange(lastRead, key),
                       before = std::exchange(same, key);

        return styles.contains(before) ? before
               : styles.contains(last) ? last
                                       : 0;
    }

    void unref(uint64_t key)
    {
        auto entry = key ? styles.find(key) : styles.end();

        if (entry != styles.end() && --entry->second.refs == 0) {
            styles.erase(entry);
            /* Its key isn't the one of this style anymore */
            Stylo::releaseStyle(document, key);
        }
    }

    void *document                       = nullptr;
    /* The element of each number, null for none */
    std::vector<DisplayNode *> nodes;
    /* The DisplayStyle of each style that was computed, by its key */
    std::unordered_map<uint64_t, Entry> styles;
    /* The last style that was read for the rules of an element (its key, maybe gone), and for any */
    std::unordered_map<uint64_t, uint64_t> byRules;
    uint64_t lastRead = 0;
    /* The bit of the style struct of each property of ComputedValues */
    uint32_t bits[ComputedValues::kCount] = {};
    /* The size of the window the document was last told */
    float width = 0, height = 0, ratio = 0;
    /* What the platform says the system covers at the edges (UIInterface::getSafeArea()) */
    float safeArea[4] = { 0, 0, 0, 0 };
    /* UIInterface::getTitleBarArea() */
    float titleBar[4] = { 0, 0, 0, 0 };
    /* What the platform says of the system (UIInterface::isDark()) : -1 before it was told */
    int dark = -1;
};

void DisplayTree::useStyles()
{
    if (m_Styler) {
        return;
    }

    Interface::UIInterface *ui = Interface::__NidiumUI;

    const std::string effects = LibraryEffect::Describe();

    Stylo::setEffects(effects.data(), effects.length());

    m_Styler           = std::make_unique<Styler>();
    m_Styler->width    = ui ? ui->getWidth() : 800;
    m_Styler->height   = ui ? ui->getHeight() : 600;
    m_Styler->ratio    = Interface::SystemInterface::GetInstance()->backingStorePixelRatio();
    m_Styler->document = Stylo::create(m_Styler->width, m_Styler->height, m_Styler->ratio);

    /* The values a DisplayStyle is made of, asked together */
    std::string names;

    for (int property = 0; property < ComputedValues::kCount; property++) {
        names += ComputedValues::Name(property);
        names += '\n';
    }

    Stylo::setProperties(m_Styler->document, names.data(), names.length(), m_Styler->bits, ComputedValues::kCount);
}

/* What the host asks for each @import of the sheet it's given */
struct SheetImports
{
    const DisplayTree::Sheet *sheet;
    /* Kept until the next one is asked */
    std::string text;

    static const char *Read(void *arg, const char *url, size_t urlLength, size_t *length)
    {
        SheetImports *imports = static_cast<SheetImports *>(arg);

        if (!imports->sheet->importer(std::string(url, urlLength), &imports->text)) {
            return nullptr;
        }

        *length = imports->text.length();

        return imports->text.data();
    }
};

uint32_t DisplayTree::addSheet(const std::string &css, const Sheet &sheet)
{
    this->useStyles();

    SheetImports imports{ &sheet, {} };

    if (sheet.importer) {
        Stylo::setImporter(m_Styler->document, SheetImports::Read, &imports);
    }

    const uint32_t number = Stylo::addSheet(m_Styler->document, css.data(), css.length(), sheet.userAgent, sheet.url.data(),
                                              sheet.url.length(), sheet.media.data(), sheet.media.length(), sheet.before);

    Stylo::setImporter(m_Styler->document, nullptr, nullptr);
    m_Context->requestFrame();

    return number;
}

void DisplayTree::removeSheet(uint32_t sheet)
{
    if (m_Styler) {
        Stylo::removeSheet(m_Styler->document, sheet);
        m_Context->requestFrame();
    }
}

bool DisplayTree::mediaMatches(const std::string &query)
{
    this->useStyles();

    /* Of the window as it is now, not as of the last frame */
    this->syncViewport();

    return Stylo::mediaMatches(m_Styler->document, query.data(), query.length());
}

bool DisplayTree::Supports(const std::string &condition)
{
    return Stylo::supports(condition.data(), condition.length());
}

std::string DisplayTree::Declared(const std::string &declarations, const std::string &property)
{
    return Styler::Text([&](char *out, size_t capacity) {
        return Stylo::declared(declarations.data(), declarations.length(), property.data(), property.length(), out, capacity);
    });
}

std::string DisplayTree::Longhands(const std::string &property)
{
    return Styler::Text([&](char *out, size_t capacity) {
        return Stylo::longhands(property.data(), property.length(), out, capacity);
    });
}

void DisplayTree::clearSheets()
{
    if (m_Styler) {
        Stylo::clearAuthorSheets(m_Styler->document);
        m_Context->requestFrame();
    }
}

void DisplayTree::adopt(DisplayNode *node, const std::string &name)
{
    this->useStyles();

    const uint32_t index = Stylo::createNode(m_Styler->document, name.data(), name.length());

    if (m_Styler->nodes.size() <= index) {
        m_Styler->nodes.resize(index + 1, nullptr);
    }

    m_Styler->nodes[index] = node;
    node->m_Owner          = this;
    node->m_StyleIndex     = index;
}

void DisplayTree::adoptHolder(DisplayNode *node, bool document)
{
    this->adopt(node, document ? "#document" : "#fragment");
    Stylo::setHolder(m_Styler->document, node->m_StyleIndex, document);
}

void DisplayTree::UpdateHasText(DisplayNode *parent)
{
    if (!parent || !parent->m_Owner) {
        return;
    }

    bool has = false;

    for (DisplayNode *child = parent->m_First; child && !has; child = child->m_Next) {
        has = child->m_Kind == DisplayNode::kText && !child->m_Text.empty();
    }

    if (has != parent->m_HasText) {
        Styler &styler = *parent->m_Owner->m_Styler;

        parent->m_HasText = has;
        Stylo::setHasText(styler.document, parent->m_StyleIndex, has);
    }
}

void DisplayTree::styleLinked(DisplayNode *node)
{
    DisplayNode *parent = node->m_Parent;
    /* The root of the tree is the document of the engine */
    const uint32_t over = !parent ? kNoStyleIndex : parent == m_Root ? 0
                          : parent->m_Owner == this ? parent->m_StyleIndex : kNoStyleIndex;

    if (over == kNoStyleIndex) {
        return;
    }

    uint32_t before = kNoStyleIndex;

    /* Among the elements : the engine knows nothing of the texts */
    for (DisplayNode *next = node->m_Next; next; next = next->m_Next) {
        if (next->m_Owner == this) {
            before = next->m_StyleIndex;
            break;
        }
    }

    Stylo::insert(m_Styler->document, over, node->m_StyleIndex, before);
}

void DisplayTree::styleUnlinked(DisplayNode *node)
{
    Stylo::remove(m_Styler->document, node->m_StyleIndex);
}

void DisplayTree::styleGone(DisplayNode *node)
{
    Styler &styler = *m_Styler;

    styler.unref(node->m_StyleKey);
    Stylo::release(styler.document, node->m_StyleIndex);

    if (node->m_StyleIndex < styler.nodes.size()) {
        styler.nodes[node->m_StyleIndex] = nullptr;
    }

    if (node->m_Moving) {
        node->m_Moving = nullptr;
        std::erase(m_Moves, node);
    }

    std::erase_if(m_Transitions, [node](const Transition &one) { return one.node == node; });

    node->m_Owner = nullptr;
}

/* A window that was resized : other media queries, other lengths of the viewport */
void DisplayTree::syncViewport()
{
    Styler &styler = *m_Styler;

    if (Interface::UIInterface *ui = Interface::__NidiumUI) {
        const float width = ui->getWidth(), height = ui->getHeight();

        const float ratio = Interface::SystemInterface::GetInstance()->backingStorePixelRatio();

        if (width != styler.width || height != styler.height || ratio != styler.ratio) {
            styler.width  = width;
            styler.height = height;
            styler.ratio  = ratio;
            Stylo::setViewport(styler.document, width, height, ratio);
        }

        const float *area = ui->getSafeArea();

        if (memcmp(area, styler.safeArea, sizeof(styler.safeArea)) != 0) {
            memcpy(styler.safeArea, area, sizeof(styler.safeArea));
            Stylo::setSafeArea(styler.document, area[0], area[1], area[2], area[3]);
        }

        const float *bar = ui->getTitleBarArea();

        if (memcmp(bar, styler.titleBar, sizeof(styler.titleBar)) != 0) {
            memcpy(styler.titleBar, bar, sizeof(styler.titleBar));
            Stylo::setTitleBarArea(styler.document, bar[0], bar[1], bar[2], bar[3]);
        }

        /* prefers-color-scheme */
        const int dark = ui->isDark() ? 1 : 0;

        if (dark != styler.dark) {
            styler.dark = dark;
            Stylo::setColorScheme(styler.document, dark);
        }
    }
}

bool DisplayTree::styleFlush()
{
    Styler &styler = *m_Styler;

    this->syncViewport();

    /* One that starts while nothing ran does it now : the last frame can be old */
    m_Time = this->now();
    Stylo::setTime(styler.document, m_Time);

    {
        NIDIUM_PROFILE_SCOPE("display trees: the styles (Stylo)");

        const uint32_t styled = Stylo::flush(styler.document);
        size_t length         = 0;

        /* The @font-face rules, before the texts are made */
        if (const char *faces = Stylo::fontFaces(styler.document, &length)) {
            const std::vector<std::string> changed = FontFaces::Get()->declare(this, std::string(faces, length));

            if (!changed.empty()) {
                this->fontsChanged(changed);
            }
        }

        this->followTransitions();

        if (styled == 0) {
            this->move();
            return false;
        }
    }

    NIDIUM_PROFILE_SCOPE("display trees: styles given to the nodes");

    size_t count          = 0;
    const uint64_t *pairs = Stylo::restyled(styler.document, &count);

    for (size_t i = 0; i + 1 < count; i += 2) {
        const uint32_t index = static_cast<uint32_t>(pairs[i]);
        const uint64_t key   = pairs[i + 1];
        DisplayNode *node    = index < styler.nodes.size() ? styler.nodes[index] : nullptr;

        if (!node || node->m_StyleKey == key) {
            continue;
        }

        auto entry = styler.styles.find(key);
        /* What it has that the style the element had doesn't : most often nothing, or a length */
        const uint32_t structs = node->m_StyleKey && (node->m_Foreign || entry == styler.styles.end())
                                     ? Stylo::styleChanges(styler.document, node->m_StyleKey, index)
                                     : Styler::kEveryStruct;

        if (entry == styler.styles.end()) {
            /* A style that wasn't seen : kept by the engine as long as a node has it, so its key stays its own */
            Stylo::retainStyle(styler.document, index);

            Styler::Entry made;
            /* Writing the values is what takes time : a new element starts from another one that looks like it */
            const uint64_t from = node->m_StyleKey ? node->m_StyleKey
                                                   : styler.alike(index, key);
            const uint32_t changes
                = node->m_StyleKey || !from
                      ? structs
                      : Stylo::styleChanges(styler.document, from, index);
            auto before = from ? styler.styles.find(from) : styler.styles.end();

            if (before == styler.styles.end()
                || changes == Styler::kEveryStruct) {
                NIDIUM_PROFILE_SCOPE("display trees: a DisplayStyle made of computed values");
                auto values = std::make_shared<ComputedValues>();

                styler.read(index, Styler::kEveryStruct, 0, values.get());
                made.style  = DisplayStyleFromComputed(values);
                made.values = std::move(values);
            } else if (changes == 0) {
                made.style  = before->second.style;
                made.values = before->second.values;
            } else {
                auto values = std::make_shared<ComputedValues>(*before->second.values);
                const uint32_t parts
                    = styler.read(index, changes | Styler::kUnknownStruct, from,
                                  values.get());

                if (parts == 0) {
                    made.style  = before->second.style;
                    made.values = before->second.values;
                } else {
                    NIDIUM_PROFILE_SCOPE("display trees: a DisplayStyle made of the one before");

                    made.style  = DisplayStyleFromComputed(values, before->second.style.get(), parts);
                    made.values = std::move(values);
                }
            }

            entry = styler.styles.emplace(key, std::move(made)).first;

            if (entry->second.style) {
                this->pictures(*entry->second.style);
            }
        }

        entry->second.refs++;

        /*
            A box that is drawn by a script and is only somewhere else, or of another size (a canvas that
            is resized is painted again) : its script isn't told, it would draw the same thing
        */
        const bool told = !node->m_Foreign || (structs & ~Styler::kPlaceStructs) != 0;

        if (node->m_Foreign && node->m_StyleKey && node->m_Style == entry->second.style && told) {
            /*
                Other computed values that make the same DisplayStyle : nothing for the tree, but what a
                script draws in the box can be made of any of them (object-fit, caret-color...). Not a style
                that was only computed again (the window resized) : it has another key and the same values.
            */
            node->m_StyleSerial++;
            this->report(node);
        }

        styler.unref(node->m_StyleKey);
        node->m_StyleKey = key;
        node->setStyle(entry->second.style, told);
    }

    this->move();

    return true;
}

/*
    The transitions that only change how a box is drawn once laid out (its opacity, its transform) : the elements keep the
    style they have, the host only works out these. What is drawn is given its style again at the end.
*/
void DisplayTree::move()
{
    Styler &styler = *m_Styler;

    if (m_NextTransition == INFINITY && m_Moves.empty()) {
        return;
    }

    NIDIUM_PROFILE_SCOPE("display trees: boxes moved by transitions");

    size_t count             = 0;
    const NstyloMoved *moved = Stylo::moves(styler.document, &count);
    std::vector<DisplayNode *> before;

    before.swap(m_Moves);

    for (size_t i = 0; i < count; i++) {
        DisplayNode *node = moved[i].node < styler.nodes.size() ? styler.nodes[moved[i].node] : nullptr;

        if (!node || !node->m_Style) {
            continue;
        }

        if (node->m_Inline || node->m_Span || node->m_Foreign || node->m_Told) {
            /* In the text of its parent, or drawn by a script : from the next frame, its style changes */
            Stylo::moveByStyle(styler.document, moved[i].node);
            continue;
        }

        StyleTransform matrix = StyleTransform::From(moved[i].values);

        if (!node->m_Moving) {
            node->m_Moving = std::make_unique<StyleTransform>(matrix);
            node->applyTransform();
        } else if (*node->m_Moving != matrix) {
            *node->m_Moving = matrix;
            node->applyTransform();
        }

        if (node->m_Away && !matrix.isIdentity()) {
            Wake(node);
        }

        node->applyOpacity(moved[i].values[15]);
        node->m_MoveStamp = m_MoveStamp + 1;
        m_Moves.push_back(node);
    }

    m_MoveStamp++;

    for (DisplayNode *node : before) {
        if (node->m_MoveStamp != m_MoveStamp) {
            node->m_Moving = nullptr;
            node->applyTransform();
            node->applyOpacity(node->m_Style ? node->m_Style->opacity : 1);
        }
    }
}
// }}}

// {{{ Fonts
static bool Names(const TextStyle &style, const std::vector<std::string> &families)
{
    return std::ranges::any_of(style.getFontFamilies(), [&](const SkString &name) {
        return std::ranges::any_of(families, [&](const std::string &family) {
            return strcasecmp(name.c_str(), family.c_str()) == 0;
        });
    });
}

void DisplayTree::fontsChanged(const std::vector<std::string> &families)
{
    std::vector<DisplayNode *> nodes;

    if (m_Root) {
        nodes.push_back(m_Root);
    }

    while (!nodes.empty()) {
        DisplayNode *node = nodes.back();
        bool named        = false;

        nodes.pop_back();

        for (auto &run : node->m_Runs) {
            if (run->m_HasOps
                && (Names(*run->m_Base, families) || std::ranges::any_of(run->m_Ops, [&](const DisplayOp &op) {
                        return op.kind == DisplayOp::kPush && Names(*op.style, families);
                    }))) {
                run->m_HasOps = false;
                named         = true;
            }
        }

        if (named) {
            Restructure(node);
        }

        for (DisplayNode *child = node->m_First; child; child = child->m_Next) {
            nodes.push_back(child);
        }
    }

    m_Context->requestFrame();
}
// }}}

// {{{ Styled elements
void DisplayNode::setId(const std::string &id)
{
    if (m_Owner) {
        Stylo::setId(m_Owner->m_Styler->document, m_StyleIndex, id.data(), id.length());
    }
}

void DisplayNode::setClasses(const std::string &classes)
{
    if (m_Owner) {
        Stylo::setClasses(m_Owner->m_Styler->document, m_StyleIndex, classes.data(), classes.length());
    }
}

void DisplayNode::setNamespace(const std::string &ns)
{
    if (m_Owner) {
        Stylo::setNamespace(m_Owner->m_Styler->document, m_StyleIndex, ns.data(), ns.length());
    }
}

void DisplayNode::setAttribute(const std::string &name, const std::string *value)
{
    if (m_Owner) {
        Stylo::setAttribute(m_Owner->m_Styler->document, m_StyleIndex, name.data(), name.length(),
                                                 value ? value->data() : nullptr, value ? value->length() : 0,
                                                 value != nullptr);
    }
}

void DisplayNode::setState(const std::string &name, bool on)
{
    if (!m_Owner) {
        return;
    }

    const uint64_t bit    = Stylo::stateBit(name.data(), name.length());
    const uint64_t states = on ? (m_States | bit) : (m_States & ~bit);

    if (states != m_States) {
        m_States = states;
        Stylo::setState(m_Owner->m_Styler->document, m_StyleIndex, states);
    }
}

std::string DisplayNode::computed(const std::string &property, const std::string &pseudo, bool displayed) const
{
    return m_Owner ? m_Owner->m_Styler->computed(m_StyleIndex, property, pseudo, displayed) : std::string();
}

/* The tree whose engine knows this node, and the number the node has there : the root of a tree is 0 */
DisplayTree *DisplayNode::styledBy(uint32_t *index, bool orRoot) const
{
    if (m_Owner) {
        *index = m_StyleIndex;

        return m_Owner;
    }

    if (orRoot && m_Tree) {
        m_Tree->useStyles();
        *index = 0;

        return m_Tree;
    }

    return nullptr;
}

int DisplayNode::matches(const std::string &selector) const
{
    uint32_t index;
    DisplayTree *tree = this->styledBy(&index, false);

    return tree ? Stylo::matches(tree->m_Styler->document, index, selector.data(), selector.length()) : 0;
}

int DisplayNode::closest(const std::string &selector, DisplayNode **found) const
{
    uint32_t index, at = kNoStyleIndex;
    DisplayTree *tree = this->styledBy(&index, false);

    if (!tree) {
        return 0;
    }

    DisplayTree::Styler *styler = tree->m_Styler.get();

    const int result = Stylo::closest(styler->document, index, selector.data(), selector.length(), &at);

    if (result == 1) {
        *found = at < styler->nodes.size() ? styler->nodes[at] : nullptr;
    }

    return result == 1 && !*found ? 0 : result;
}

int DisplayNode::query(const std::string &selector, bool all, std::vector<DisplayNode *> *found) const
{
    uint32_t index;
    DisplayTree *tree = this->styledBy(&index, true);

    if (!tree) {
        return 0;
    }

    DisplayTree::Styler *styler = tree->m_Styler.get();

    size_t count           = 0;
    const uint32_t *matched = Stylo::query(styler->document, index, selector.data(), selector.length(), all, &count);

    if (!matched) {
        return -1;
    }

    for (size_t i = 0; i < count; i++) {
        if (DisplayNode *node = matched[i] < styler->nodes.size() ? styler->nodes[matched[i]] : nullptr) {
            found->push_back(node);
        }
    }

    return 1;
}
// }}}

// {{{ DisplayTree : what it's told
DisplayTree::DisplayTree(CanvasHandler *host, DisplayNode *root, Frontend::Context *context)
    : m_Host(host), m_Root(root), m_Context(context)
{
    root->m_Tree   = this;
    root->m_Canvas = host;

    host->setDisplayTree(this);
    context->addDisplayTree(this);

    this->attached(root);
    Restructure(root);
}

DisplayTree::~DisplayTree()
{
    this->clear();
    this->stopBars();

    while (!m_Scrollers.empty()) {
        this->unfollow(m_Scrollers.back());
    }

    /* The nodes can go after it (they are finalized in any order), and so can their texts */
    for (DisplayRun *run : m_Atomic) {
        run->m_AtomicIn = nullptr;
    }

    if (m_Styler) {
        for (DisplayNode *node : m_Styler->nodes) {
            if (node) {
                node->m_Owner      = nullptr;
                node->m_StyleIndex = UINT32_MAX;
                node->m_StyleKey   = 0;
            }
        }
    }

    if (m_Host) {
        m_Host->setDisplayTree(nullptr);
    }

    if (m_Root) {
        m_Root->m_Tree = nullptr;
    }

    FontFaces::Get()->forget(this);
    m_Context->removeDisplayTree(this);
}

/* Nothing is displayed anymore : the boxes go, the nodes stay */
void DisplayTree::clear()
{
    for (DisplayNode *box : m_Queue) {
        if (box) {
            box->m_Queued = -1;
        }
    }

    m_Queue.clear();

    if (!m_Root) {
        return;
    }

    for (DisplayNode *child = m_Root->m_First; child; child = child->m_Next) {
        if (child->m_Kind == DisplayNode::kElement) {
            Drop(child);
        }
    }

    KeepScroll(m_Root);
    m_Root->m_Scroll.reset();
    m_Root->m_Runs.clear();
    m_Root->m_Children.clear();
    m_Root->m_Canvas   = nullptr;
    m_Root->m_NeedSync = true;
}

void DisplayTree::hostIsGone()
{
    m_Host = nullptr;
    this->clear();
}

void DisplayTree::rootIsGone()
{
    this->clear();
    m_Root = nullptr;
}

void DisplayTree::queue(DisplayNode *box)
{
    if (box->m_Queued < 0) {
        box->m_Queued = static_cast<int32_t>(m_Queue.size());
        m_Queue.push_back(box);
    }
}

void DisplayTree::attached(DisplayNode *box)
{
    /* What changed in it while it wasn't in the tree, or just before it was moved (detached()) */
    if (box->m_Kind == DisplayNode::kElement && (box->m_NeedSync || box->m_Dirty)) {
        this->queue(box);
    }

    if (box->m_Scrolls) {
        this->follow(box);
    }

    for (DisplayNode *child = box->m_First; child; child = child->m_Next) {
        if (child->m_Kind == DisplayNode::kElement) {
            this->attached(child);
        }
    }
}

/* The pictures of a style that was just made : the ones another one has are the same objects, the others are asked */
void DisplayTree::pictures(const DisplayStyle &style)
{
    if (!style.box || !style.box->pictures) {
        return;
    }

    for (const BoxLayer &layer : *style.box->layers) {
        if (!layer.picture) {
            continue;
        }

        std::weak_ptr<BoxPicture> &known = m_Pictures[layer.picture->url];

        if (std::shared_ptr<BoxPicture> same = known.lock()) {
            layer.picture = std::move(same);
        } else {
            known = layer.picture;
            m_Asked.push_back(layer.picture->url);
        }
    }
}

void DisplayTree::setPicture(const std::string &url, std::shared_ptr<const BoxImage> image)
{
    std::erase_if(m_Pictures, [](const auto &entry) { return entry.second.expired(); });

    auto found = m_Pictures.find(url);

    if (found == m_Pictures.end() || !m_Styler) {
        return;
    }

    const std::shared_ptr<BoxPicture> picture = found->second.lock();

    picture->image = std::move(image);

    for (DisplayNode *node : m_Styler->nodes) {
        if (node && node->m_Style && node->m_Style->box && node->m_Style->box->pictures
            && std::ranges::any_of(*node->m_Style->box->layers,
                                   [&](const BoxLayer &layer) { return layer.picture == picture; })) {
            Paints(node);
        }
    }

    m_Context->requestFrame();
}

void DisplayTree::report(DisplayNode *box)
{
    if (!box->m_Reported) {
        box->m_Reported = true;
        m_Changed.push_back(box);
    }
}

void DisplayTree::followTransitions()
{
    Styler &styler = *m_Styler;
    uint32_t index = 0, step = 0;
    double elapsed = 0;
    char name[128];

    while (const size_t length = Stylo::takeTransition(styler.document, &index, &step, &elapsed, name, sizeof(name))) {
        DisplayNode *node = index < styler.nodes.size() ? styler.nodes[index] : nullptr;

        if (node) {
            m_Transitions.push_back({ node, step, elapsed, std::string(name, length) });
        }
    }

    m_NextTransition = Stylo::nextTransition(styler.document);
}

std::vector<DisplayTree::Transition> DisplayTree::takeTransitions()
{
    return std::exchange(m_Transitions, {});
}

double DisplayTree::now() const
{
    const uint64_t time = m_NextTransition == 0 ? m_Context->getFrameTime() : Core::Utils::GetTick();

    return std::max(m_Time, time / 1e9);
}

/* Asked when nothing else needs a frame : what is laid out is what the last one left */
bool DisplayTree::needsFrame(uint64_t time)
{
    if (!m_Transitions.empty()) {
        return true;
    }

    if (m_NextTransition > time / 1e9) {
        return false;
    }

    if (m_NextTransition == 0 && !this->anyShows()) {
        /* None of it can be seen : until one starts, starts again or ends. A scroll, or anything else that changes, runs a
           frame, after which it's looked at again. */
        m_NextTransition = Stylo::nextStep(m_Styler->document);

        return m_NextTransition <= time / 1e9;
    }

    return true;
}

uint64_t DisplayTree::nextFrame(uint64_t time) const
{
    /* (more than an hour is never, for who waits) */
    const double wait = m_NextTransition - time / 1e9;

    return wait > 3600 ? UINT64_MAX
                       : static_cast<uint64_t>(std::max(wait, 0.) * 1e9);
}

bool DisplayTree::anyShows()
{
    size_t count = 0;

    if (this->shows(m_Shows)) {
        return true;
    }

    const uint32_t *running = Stylo::running(m_Styler->document, &count);

    /* (shows() asks the host other things) */
    for (const uint32_t index : std::vector<uint32_t>(running, running + count)) {
        if (this->shows(index)) {
            m_Shows = index;
            return true;
        }
    }

    return false;
}

bool DisplayTree::shows(uint32_t index)
{
    const Styler &styler = *m_Styler;
    DisplayNode *node    = index < styler.nodes.size() ? styler.nodes[index] : nullptr;
    const uint32_t how   = node ? Stylo::animated(styler.document, index) : 0;
    std::vector<StyleTransform> way;

    if (how == 0) {
        return false;
    }

    for (const DisplayNode *at = node->m_Parent; at; at = at->m_Parent) {
        if (at->m_Away) {
            /* In a row of a long list that isn't made */
            return false;
        }
    }

    if (how == 1) {
        return true;
    }

    for (const DisplayNode *at = node->m_Parent; at; at = at->m_Parent) {
        const uint32_t moved = Stylo::animated(styler.document, at->m_StyleIndex);

        if (moved == 1 || moved == 3) {
            /* It goes where what it's in goes too */
            return true;
        }
    }

    if (how == 3 && node->m_Canvas) {
        size_t count             = 0;
        const NstyloMoved *moved = Stylo::way(styler.document, index, &count);

        for (size_t i = 0; i < count; i++) {
            way.push_back(StyleTransform::From(moved[i].values));
        }
    }

    /* In the text of a box, it's this box that shows it */
    while (node && !node->m_Canvas) {
        node = node->m_Parent;
    }

    return !node || node->m_Canvas->mayShow(way);
}

bool DisplayNode::animate(uint32_t id, const std::string &css, const std::string &easing, const NstyloTiming &timing)
{
    return m_Owner
           && Stylo::animate(m_Owner->m_Styler->document, m_StyleIndex, id, css.data(), css.length(), easing.data(), easing.length(),
                             &timing);
}

bool DisplayNode::timeAnimation(uint32_t id, const NstyloTiming *timing)
{
    return m_Owner && Stylo::timeAnimation(m_Owner->m_Styler->document, m_StyleIndex, id, timing);
}

std::vector<DisplayNode *> DisplayTree::takeChanged()
{
    std::vector<DisplayNode *> changed = std::move(m_Changed);

    m_Changed.clear();

    for (DisplayNode *box : changed) {
        box->m_Reported = false;
    }

    return changed;
}

void DisplayTree::detached(DisplayNode *box)
{
    if (box->m_Queued >= 0) {
        m_Queue[box->m_Queued] = nullptr;
        box->m_Queued          = -1;
    }

    if (box->m_Reported) {
        box->m_Reported = false;
        Erase(m_Changed, box);
    }

    if (box->m_Scroll) {
        this->unfollow(box);
    }

    if (box->m_Long) {
        this->forgetRows(box);
        /* It's looked at when it comes back, or its rows would stay away */
        box->m_NeedSync = true;
    }

    if (box->m_Anchor) {
        this->forgetAnchor(box);
    }

    for (DisplayNode *child = box->m_First; child; child = child->m_Next) {
        this->detached(child);
    }
}

void DisplayTree::Restructure(DisplayNode *box)
{
    while (box->m_Span && box->m_Parent) {
        box = box->m_Parent;
    }

    DisplayTree *tree = box->tree();

    if (box->m_Inline && box->m_Parent) {
        /* An inline box that had a block inside may be a part of the text of its parent again */
        DisplayNode *up = box->m_Parent;

        while (up->m_Span && up->m_Parent) {
            up = up->m_Parent;
        }

        up->m_NeedSync = true;

        if (tree) {
            tree->queue(up);
        }
    }

    box->m_NeedSync = true;

    if (tree) {
        tree->queue(box);
    }
}

void DisplayTree::Detach(DisplayItem *item)
{
    if (item->m_Holder) {
        Erase(item->m_Holder->m_Children, item);
        item->m_Holder = nullptr;
    }

    if (item->m_Canvas) {
        item->m_Canvas->removeFromParent();
    }
}

/* What laid it out may be gone before it's laid out again. What is in an inline box was, with it, by the box of the text */
void DisplayTree::ForgetLayoutParent(DisplayNode *box)
{
    box->m_LayoutParent = nullptr;

    if (!box->m_Span) {
        return;
    }

    for (DisplayNode *child = box->m_First; child; child = child->m_Next) {
        ForgetLayoutParent(child);
    }
}

void DisplayTree::Drop(DisplayNode *box)
{
    for (DisplayNode *child = box->m_First; child; child = child->m_Next) {
        if (child->m_Kind == DisplayNode::kElement) {
            Drop(child);
        }
    }

    if (box->m_PartOf) {
        box->m_PartOf->forget(box);
        box->m_PartOf = nullptr;
    }

    if (box->m_Anchor) {
        if (DisplayTree *tree = box->tree()) {
            tree->forgetAnchor(box);
        }
    }

    box->m_Own = nullptr;
    box->m_Runs.clear();

    if (box->m_Holder) {
        Erase(box->m_Holder->m_Children, static_cast<DisplayItem *>(box));
        box->m_Holder = nullptr;
    }

    KeepScroll(box);

    if (box->m_Foreign) {
        /* Not the tree's : out of what had it, and the box of the element when it's displayed again */
        if (box->m_Canvas) {
            box->m_Canvas->setMeasure(nullptr);
            box->m_Canvas->removeFromParent();
        }
    } else if (!box->m_Tree) {
        delete box->m_Canvas;
        box->m_Canvas = nullptr;
    }

    box->m_Children.clear();
    box->m_Span         = false;
    box->m_NeedSync     = true;
    box->m_Dirty        = true;
    box->m_LayoutParent = nullptr;
    box->m_ItemOf       = -1;
    NotAway(box);
}

void DisplayTree::Styles(DisplayNode *box)
{
    if (!box->m_Canvas || box->m_Tree || !box->m_Style) {
        return;
    }

    const int drag = box->m_Style->drag;

    box->m_Canvas->setWindowDrag(drag < 0 ? CanvasHandler::kWindowDrag_Inherit
                                 : drag ? CanvasHandler::kWindowDrag_Yes : CanvasHandler::kWindowDrag_No);

    /* (what the wheel scrolls is found by the canvases, not by hit()) */
    const int pointer = box->m_Style->pointer;

    box->m_Canvas->setPointerEvents(pointer < 0 ? CanvasHandler::kPointerEvents_Inherit
                                    : pointer ? CanvasHandler::kPointerEvents_Auto : CanvasHandler::kPointerEvents_None);
    box->m_Canvas->setKept(box->m_Style->kept);
}

void DisplayTree::Paints(DisplayNode *box)
{
    if (!box->m_Canvas || box->m_Tree) {
        return;
    }

    if (box->m_Foreign) {
        /* Painted by who gave the canvas */
        box->m_Canvas->wearBox(box->boxStyle());
        box->m_Canvas->setCorners(box->m_Style ? box->m_Style->content.corners
                                               : BoxCorners());
        box->m_Canvas->invalidate();

        return;
    }

    std::shared_ptr<BoxContent> content;

    if (box->m_Image && box->m_Style && !box->m_Style->hidden) {
        content        = std::make_shared<BoxContent>(box->m_Style->content);
        content->image = box->m_Image;
    }

    box->m_Canvas->setBox(box->boxStyle(), box->m_Own ? box->m_Own->m_Paragraph : nullptr, std::move(content));
}

bool DisplayTree::displayed(const DisplayNode *box) const
{
    for (const DisplayNode *node = box; node; node = node->m_Parent) {
        if (node == m_Root) {
            return m_Host != nullptr;
        }

        if (!node->m_Style || (node != box && node->m_Away)) {
            return false;
        }
    }

    return false;
}
// }}}

// {{{ DisplayTree : the boxes
CanvasHandler *DisplayTree::newCanvas()
{
    return new CanvasHandler(NAN, NAN, m_Context);
}

CanvasHandler *DisplayTree::canvasOf(DisplayNode *box)
{
    if (!box->m_Canvas) {
        box->m_Canvas = this->newCanvas();

        if (box->m_Opacity != 1) {
            box->m_Canvas->setPropOpacity(box->m_Opacity);
        }

        box->applyTransform();

        Paints(box);
        Styles(box);
    }

    return box->m_Canvas;
}

bool DisplayTree::flush()
{
    if (m_Root && m_Host) {
        this->followHost();
    }

    const bool styled = m_Styler && m_Root && m_Host && this->styleFlush();

    if (styled) {
        this->overscrollHost();
    }

    if (m_Queue.empty()) {
        return styled;
    }

    if (!m_Root || !m_Host) {
        this->clear();

        return false;
    }

    m_Passes = 0;
    m_Moved  = true;

    /* Looking at a box can queue others */
    for (size_t i = 0; i < m_Queue.size(); i++) {
        DisplayNode *box = m_Queue[i];

        if (!box) {
            continue;
        }

        box->m_Queued = -1;

        if (!box->m_Canvas && box->m_Parent && box->m_Parent->m_NeedSync && box->m_Parent->m_Queued != -1) {
            /* With its parent, which says if it's a row that can wait. What it has waits with it */
            box->m_Queued = DisplayNode::kWithParent;
            continue;
        }

        /* A part of a text is looked at with the box that has it */
        if (!box->hasBox() || box->m_Span || box->m_Inline || !this->displayed(box)) {
            continue;
        }

        if (box->m_NeedSync && !box->m_LineBreak) {
            this->syncChildren(box);
        }

        if (box->m_Dirty && box->m_LayoutParent && box->m_Canvas) {
            this->layout(box, box->m_LayoutParent, box->m_ItemOf);
        }
    }

    for (DisplayNode *box : m_Queue) {
        if (box && box->m_Queued == DisplayNode::kWithParent) {
            box->m_Queued = -1;
        }
    }

    m_Queue.clear();

    return true;
}

/*
    What the canvas of |box| has, in the order of the tree : the boxes of the
    children of its node and the runs of its text
*/
void DisplayTree::syncChildren(DisplayNode *box)
{
    box->m_NeedSync = false;

    CanvasHandler *canvas     = this->canvasOf(box);
    const DisplayStyle *style = box->m_Style.get();
    const bool flex           = box->m_Mode == DisplayStyle::kInFlex;
    DisplayPen pen            = { box, flex, !style || style->wrap };

    /* What isn't made of its children displays none of them */
    if (!box->m_Leaf && !box->m_Away) {
        this->considerRows(box);
        this->collect(box, pen, true, style ? style->lines : DisplayStyle::Lines());
    }

    this->endRun(pen);

    auto &runs = box->m_Runs;

    for (size_t i = pen.runs; i < runs.size(); i++) {
        this->dropRun(runs[i].get());
    }

    if (runs.size() > pen.runs) {
        runs.resize(pen.runs);
    }

    std::vector<DisplayItem *> &list = pen.list;

    if (flex) {
        /* What is laid out, drawn and under the mouse follows the order of the canvases */
        auto before = [](const DisplayItem *a, const DisplayItem *b) {
            auto order = [](const DisplayItem *item) {
                return item->m_IsRun ? 0 : static_cast<const DisplayNode *>(item)->m_Style->order;
            };

            return order(a) < order(b);
        };

        if (!std::is_sorted(list.begin(), list.end(), before)) {
            std::stable_sort(list.begin(), list.end(), before);
        }
    }

    DisplayRun *own = nullptr;

    /* A box that only has text is the canvas of that text, unless the canvas is painted by somebody else */
    if (list.size() == 1 && list[0]->m_IsRun && !flex && style && style->ownsText && !box->m_Foreign) {
        DisplayRun *first = static_cast<DisplayRun *>(list[0]);

        if (first->m_Atoms.empty()) {
            own = first;
        }
    }

    if (box->m_Own && box->m_Own != own) {
        this->disown(box);
    }

    if (own) {
        if (box->m_Own != own) {
            if (!own->m_Children.empty()) {
                this->order(own, {});
            }

            Detach(own);
            own->releaseCanvases();
            this->order(box, {});

            own->m_Self   = true;
            own->m_Canvas = own->m_Leaf = canvas;
            own->m_Changed = true;
            box->m_Own     = own;
        }

        if (own->m_Changed) {
            own->m_Changed = false;
            canvas->setMeasure(own->m_Paragraph);
            Paints(box);
        }

        return;
    }

    /* Text gets narrower in a row, never lower than its lines */
    const int shrink = flex && style && style->row ? 1 : 0;

    for (DisplayItem *item : list) {
        if (item->m_IsRun) {
            this->settle(static_cast<DisplayRun *>(item), shrink);
        } else {
            DisplayNode *child = static_cast<DisplayNode *>(item);

            if (child->m_Dirty || child->m_ItemOf != box->m_Mode || child->m_LayoutParent != box) {
                this->layout(child, box, box->m_Mode);
            }
        }
    }

    this->order(box, std::move(list));
}

/*
    Goes through the children of |parent| : the box that is looked at (|top|)
    or a span of its text. Text, spans and atoms are added to the run of
    |pen|, a block ends it. |lines| : what is drawn on the text of |parent|.
    Returns false when a span has a block inside : it isn't one.
*/
bool DisplayTree::collect(DisplayNode *parent, DisplayPen &pen, bool top, const DisplayStyle::Lines &lines)
{
    const DisplayStyle *style = parent->m_Style.get();
    /* The children of a flex container are its items, whatever they are */
    const bool items = top && pen.flex;

    for (DisplayNode *child = parent->m_First; child; child = child->m_Next) {
        if (child->m_Kind == DisplayNode::kText) {
            if (style) {
                this->addText(pen, child->m_Text, *style);
            }

            continue;
        }

        if (!child->m_Style) {
            continue;
        }

        if (child->m_LineBreak) {
            /* A line ends here */
            pen.newline = static_cast<int>(pen.ops.size());
            pen.ops.push_back({ DisplayOp::kText, nullptr, nullptr, u"\n" });
            pen.length++;
            pen.last    = 0;
            pen.content = true;
            continue;
        }

        if (child->m_OutOfFlow) {
            if (child->m_NeedSync) {
                this->syncChildren(child);
            }

            pen.out.push_back(child);
            continue;
        }

        if (child->m_Inline) {
            if (!items) {
                const size_t marks[4] = { pen.ops.size(), pen.spans.size(), pen.atoms.size(), pen.out.size() };
                const size_t length   = pen.length;
                const int last = pen.last, trim = pen.trim, newline = pen.newline;
                const bool content = pen.content;
                const float opacity = pen.opacity;
                const DisplayStyle::Lines inner = DisplayStyle::Merge(lines, child->m_Style->lines);

                pen.opacity *= child->m_Style->opacity;
                pen.ops.push_back({ DisplayOp::kPush, child->m_Style->textStyle(inner, true, pen.opacity), nullptr, {} });

                const bool inlines = this->collect(child, pen, false, inner);

                pen.opacity = opacity;

                if (inlines) {
                    pen.ops.push_back({ DisplayOp::kPop, nullptr, nullptr, {} });
                    pen.spans.push_back({ child, length, pen.length });

                    if (!child->m_Span) {
                        this->toSpan(child);
                        child->m_Span = true;
                    }

                    child->m_NeedSync = false;
                    continue;
                }

                /* It has a block : everything it added is taken back, it's a block too */
                pen.ops.resize(marks[0]);
                pen.spans.resize(marks[1]);
                pen.atoms.resize(marks[2]);
                pen.out.resize(marks[3]);
                pen.length  = length;
                pen.last    = last;
                pen.content = content;
                pen.trim    = trim;
                pen.newline = newline;

                if (!top) {
                    return false;
                }
            }

            if (child->m_Span || !child->m_Canvas || child->m_NeedSync) {
                child->m_Span = false;
                this->syncChildren(child);
            }
        } else {
            if (child->m_Away && !parent->m_Long) {
                /* A row that isn't in a long list anymore */
                Wake(child);
            }

            if (child->m_NeedSync) {
                if (top && parent->m_Long && !child->m_Canvas && MayWait(child)) {
                    child->m_Away = true;
                }

                this->syncChildren(child);
            }

            if (child->m_InlineLevel && !items) {
                /* An atom : a place is kept for it in the text */
                pen.ops.push_back({ DisplayOp::kAtom, nullptr, child, {} });
                pen.atoms.push_back(child);
                pen.length++;
                pen.last    = 1;
                pen.content = true;
                pen.newline = -1;
                continue;
            }
        }

        if (!top) {
            return false;
        }

        this->endRun(pen);
        pen.list.push_back(child);
    }

    return true;
}

static bool IsBlank(char16_t c)
{
    return c == u' ' || c == u'\t' || c == u'\r' || c == u'\f';
}

/* The capital of a letter of the Latin, Greek and Cyrillic alphabets : the others are left as they are */
static char16_t Upper(char16_t c)
{
    if ((c >= u'a' && c <= u'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) || (c >= 0x3B1 && c <= 0x3C9 && c != 0x3C2)
        || (c >= 0x430 && c <= 0x44F)) {
        return c - 0x20;
    }

    if (c == 0xFF) {
        return 0x178;
    }

    if (c >= 0x450 && c <= 0x45F) {
        return c - 0x50;
    }

    /* The i without a dot */
    if (c == 0x131) {
        return u'I';
    }

    if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) {
        return c & ~1;
    }

    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) {
        return (c & 1) ? c : c - 1;
    }

    return c;
}

static char16_t Lower(char16_t c)
{
    if ((c >= u'A' && c <= u'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7) || (c >= 0x391 && c <= 0x3A9 && c != 0x3A2)
        || (c >= 0x410 && c <= 0x42F)) {
        return c + 0x20;
    }

    if (c == 0x178) {
        return 0xFF;
    }

    if (c >= 0x400 && c <= 0x40F) {
        return c + 0x50;
    }

    /* The I with a dot */
    if (c == 0x130) {
        return u'i';
    }

    if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) {
        return c | 1;
    }

    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) {
        return (c & 1) ? c + 1 : c;
    }

    return c;
}

/* Adds the text of a node to the run of |pen|, as the white space of its parent says */
void DisplayTree::addText(DisplayPen &pen, const std::u16string &data, const DisplayStyle &style)
{
    std::u16string string;

    if (style.collapse) {
        string.reserve(data.size());

        for (size_t i = 0; i < data.size();) {
            const char16_t c = data[i];

            if (!IsBlank(c) && c != u'\n') {
                string.push_back(c);
                i++;
                continue;
            }

            /* Several are one space ; the new lines that are kept take what is around them */
            size_t feeds = 0;

            for (; i < data.size() && (IsBlank(data[i]) || data[i] == u'\n'); i++) {
                feeds += data[i] == u'\n';
            }

            if (style.newlines && feeds > 0) {
                string.append(feeds, u'\n');
            } else {
                string.push_back(u' ');
            }
        }

        /* A space at the start of a line, or after another one, isn't displayed */
        if (pen.last != 1 && !string.empty() && string[0] == u' ') {
            string.erase(0, 1);
        }
    } else {
        string = data;
    }

    if (string.empty()) {
        return;
    }

    const char16_t end = string.back();

    switch (style.transform) {
        case DisplayStyle::kUppercase:
            for (char16_t &c : string) {
                c = Upper(c);
            }
            break;
        case DisplayStyle::kLowercase:
            for (char16_t &c : string) {
                c = Lower(c);
            }
            break;
        case DisplayStyle::kCapitalize:
            for (size_t i = 0; i < string.size(); i++) {
                if (i == 0 || IsBlank(string[i - 1]) || string[i - 1] == u'\n') {
                    string[i] = Upper(string[i]);
                }
            }
            break;
        default:
            break;
    }

    if (style.nowrap && pen.wrap) {
        /* Text that doesn't break in a text that does */
        std::replace(string.begin(), string.end(), u' ', u' ');
    }

    pen.last    = style.collapse ? (end == u' ' ? 2 : (end == u'\n' ? 0 : 1)) : 1;
    pen.trim    = static_cast<int>(pen.ops.size());
    pen.newline = end == u'\n' ? static_cast<int>(pen.ops.size()) : -1;
    pen.length += string.size();
    pen.content = true;
    pen.ops.push_back({ DisplayOp::kText, nullptr, nullptr, std::move(string) });
}

/*
    The run of |pen| is complete : it's the next one of its box, whose
    paragraph is only made again when what it's made of changed
*/
void DisplayTree::endRun(DisplayPen &pen)
{
    if (pen.content) {
        std::vector<DisplayOp> &ops = pen.ops;
        DisplayNode *owner          = pen.box;
        /* The root has none */
        static const DisplayStyle unstyled;
        const DisplayStyle &style   = owner->m_Style ? *owner->m_Style : unstyled;

        if (pen.last == 2 && pen.trim >= 0 && !ops[pen.trim].text.empty()) {
            /* The space that ends the last line isn't displayed */
            ops[pen.trim].text.pop_back();
            pen.length--;
        }

        if (pen.newline >= 0) {
            /* A line that ends the text has no line after it, but is one even when it's empty */
            std::u16string &text = ops[pen.newline].text;

            if (!text.empty()) {
                text.pop_back();
            }

            if (text.empty() && pen.length == 1) {
                text = u"​";
            }
        }

        const size_t index = pen.runs++;

        if (index == owner->m_Runs.size()) {
            owner->m_Runs.push_back(std::make_unique<DisplayRun>(owner));
        }

        DisplayRun *run = owner->m_Runs[index].get();
        std::shared_ptr<const TextStyle> base = style.textStyle(style.lines, false);
        const bool same
            = run->m_HasOps && DisplayOp::SameStyle(run->m_Base, base)
              && run->m_Align == style.align && run->m_Rtl == style.rtl
              && run->m_Wrap == style.wrap && run->m_Words == style.words
              && run->m_KeepsWords == style.keepsWords
              && run->m_MaxLines == style.maxLines && run->m_Ops == ops;

        if (same) {
            /* (the atoms are the same ones, but not the vector of the run : it would be empty before it lets them go) */
            run->setParts(std::move(pen.spans), std::move(pen.atoms));
        } else {
            run->setParts(std::move(pen.spans), std::move(pen.atoms));
            run->m_Ops      = std::move(ops);
            run->m_HasOps   = true;
            run->m_Base     = std::move(base);
            run->m_Align    = style.align;
            run->m_Rtl      = style.rtl;
            run->m_Wrap     = style.wrap;
            run->m_Words      = style.words;
            run->m_KeepsWords = style.keepsWords;
            run->m_MaxLines = style.maxLines;
            run->m_Changed  = true;
            this->build(run);
        }

        pen.list.push_back(run);
    }

    for (DisplayNode *box : pen.out) {
        pen.list.push_back(box);
    }

    pen.ops.clear();
    pen.spans.clear();
    pen.atoms.clear();
    pen.out.clear();
    pen.length  = 0;
    pen.last    = 0;
    pen.content = false;
    pen.trim    = -1;
    pen.newline = -1;
}

/* Makes the paragraph of a run */
void DisplayTree::build(DisplayRun *run)
{
    ParagraphStyle style;

    style.setTextStyle(*run->m_Base);
    style.setApplyRoundingHack(false);
    style.setReplaceTabCharacters(true);
    style.setTextAlign(run->m_Align);
    style.setWordBreaking(run->m_Words);

    if (run->m_Rtl) {
        style.setTextDirection(TextDirection::kRtl);
    }

    if (run->m_MaxLines > 0) {
        style.setMaxLines(run->m_MaxLines);
        style.setEllipsis(SkString("\xE2\x80\xA6"));
    }

    Paragraph *paragraph = run->m_Paragraph.get();

    float around = Paragraph::Around(*run->m_Base);

    paragraph->begin(style, run->m_Wrap);
    paragraph->pushStyle(*run->m_Base);

    for (const DisplayOp &op : run->m_Ops) {
        switch (op.kind) {
            case DisplayOp::kText:
                if (!op.text.empty()) {
                    paragraph->addText(op.text.data(), op.text.size());
                }
                break;
            case DisplayOp::kPush:
                paragraph->pushStyle(*op.style);
                around = std::max(around, Paragraph::Around(*op.style));
                break;
            case DisplayOp::kPop:
                paragraph->pop();
                break;
            case DisplayOp::kAtom:
                if (op.atom) {
                    paragraph->addPlaceholder(op.atom->m_AtomWidth, op.atom->m_AtomHeight, op.atom->m_AtomBaseline,
                                              op.atom->m_Style ? op.atom->m_Style->atomAlign
                                                               : Paragraph::Align::kBaseline);
                }
                break;
        }
    }

    /* What is left out of a text that has an ellipsis isn't kept */
    paragraph->setSpills(around, run->m_MaxLines == 0
                                     && (run->m_KeepsWords || !run->m_Wrap));
    run->m_Revision = -1;
    m_Built++;
}

/* The layout of what the tree makes of a run : the canvas of its text, and the one that has it with its atoms */
static YGNodeConstRef RunLayout(bool relative, int shrink)
{
    static YGNodeRef nodes[2][2] = { { nullptr, nullptr }, { nullptr, nullptr } };
    YGNodeRef &node = nodes[relative ? 1 : 0][shrink ? 1 : 0];

    if (!node) {
        node = YGNodeNewWithConfig(CanvasHandler::LayoutConfig());

        YGNodeStyleSetPositionType(node, relative ? YGPositionTypeRelative : YGPositionTypeStatic);
        YGNodeStyleSetFlexShrink(node, shrink);
    }

    return node;
}

/* Gives a run its canvases, and its atoms theirs. |shrink| : how it gets narrower in its box */
void DisplayTree::settle(DisplayRun *run, int shrink)
{
    if (!run->m_Leaf) {
        run->m_Leaf = run->m_Canvas = this->newCanvas();
        run->m_Leaf->setBox(nullptr, run->m_Paragraph);
        run->m_Shrink  = -1;
        run->m_Changed = true;
    }

    CanvasHandler *leaf = run->m_Leaf;

    if (!run->m_Atoms.empty() && run->m_Canvas == leaf) {
        /* The canvas that measures the text can't have children : both are in another one */
        CanvasHandler *container = this->newCanvas();

        Detach(run);
        container->addChild(leaf);
        leaf->setLayoutFrom(RunLayout(false, 0));
        run->m_Canvas = container;
        run->m_Shrink = -1;
    }

    if (run->m_Shrink != shrink) {
        run->m_Shrink = shrink;
        run->m_Canvas->setLayoutFrom(RunLayout(run->m_Canvas != leaf, shrink));
        run->m_Changed = true;
    }

    if (run->m_Changed) {
        run->m_Changed = false;

        leaf->setMeasure(run->m_Paragraph);
        leaf->invalidate();
    }

    if (!run->m_Atoms.empty() || !run->m_Children.empty()) {
        for (DisplayNode *atom : run->m_Atoms) {
            if (atom->m_Dirty || atom->m_ItemOf != DisplayStyle::kAtom || atom->m_LayoutParent != run->m_Owner) {
                this->layout(atom, run->m_Owner, DisplayStyle::kAtom);
            }
        }

        this->order(run, std::vector<DisplayItem *>(run->m_Atoms.begin(), run->m_Atoms.end()));

        if (run->m_Atoms.empty()) {
            m_Atomic.erase(run);
            run->m_AtomicIn = nullptr;
        } else {
            if (run->m_AtomicIn && run->m_AtomicIn != this) {
                /* Its box was in another tree */
                run->m_AtomicIn->runIsGone(run);
            }

            m_Atomic.insert(run);
            run->m_AtomicIn = this;
        }
    }
}

/* The canvas of a box isn't the one of its text anymore */
void DisplayTree::disown(DisplayNode *box)
{
    DisplayRun *run = box->m_Own;

    box->m_Canvas->setMeasure(nullptr);
    box->m_Own = nullptr;

    Paints(box);

    run->m_Self   = false;
    run->m_Canvas = run->m_Leaf = nullptr;
    run->m_Shrink  = -1;
    run->m_Changed = true;
}

/* A run isn't one of its box anymore */
void DisplayTree::dropRun(DisplayRun *run)
{
    if (run->m_Self) {
        this->disown(run->m_Owner);
    } else if (run->m_Canvas) {
        if (!run->m_Children.empty()) {
            this->order(run, {});
        }

        Detach(run);
    }
}

/* A box becomes a part of the text of its parent : it has no canvas anymore, nor what was in it */
void DisplayTree::toSpan(DisplayNode *box)
{
    for (auto &run : box->m_Runs) {
        this->dropRun(run.get());
    }

    box->m_Runs.clear();

    for (DisplayItem *child : std::vector<DisplayItem *>(box->m_Children)) {
        if (child->m_Holder == box) {
            Detach(child);
        }
    }

    box->m_Children.clear();

    if (box->m_Canvas) {
        Detach(box);
        delete box->m_Canvas;

        box->m_Canvas       = nullptr;
        box->m_LayoutParent = nullptr;
        box->m_ItemOf       = -1;
        box->m_Dirty        = true;
        NotAway(box);
    }
}

/*
    Puts the canvases of |list| in the one of |holder| (a box, or a run for
    its atoms), in this order, moving as few as possible, and takes out the
    ones that aren't in the list anymore
*/
void DisplayTree::order(DisplayItem *holder, std::vector<DisplayItem *> list)
{
    std::vector<DisplayItem *> old = std::move(holder->m_Children);
    CanvasHandler *canvas          = holder->m_Canvas;
    const uint32_t stamp           = ++m_Stamp;
    size_t j                       = 0;
    DisplayScroll *scroll = holder->m_IsRun ? nullptr : static_cast<DisplayNode *>(holder)->m_Scroll.get();
    CanvasHandler *bar    = scroll ? scroll->bar.get() : nullptr;

    holder->m_Children.clear();

    for (DisplayItem *child : list) {
        child->m_Stamp = stamp;

        while (j < old.size() && (old[j]->m_Holder != holder || old[j]->m_Moved == stamp)) {
            j++;
        }

        if (j < old.size() && old[j] == child) {
            j++;
            continue;
        }

        /* It may be further in the old list, to be skipped there : one that only changed its place */
        child->m_Moved = stamp;

        if (child->m_Holder && child->m_Holder != holder) {
            Erase(child->m_Holder->m_Children, child);
        }

        if (j < old.size()) {
            canvas->insertBefore(child->m_Canvas, old[j]->m_Canvas);
        } else {
            /* Under its bar, when it has one */
            canvas->insertBefore(child->m_Canvas, bar);
        }

        child->m_Holder = holder;
    }

    for (DisplayItem *item : old) {
        if (item->m_Stamp != stamp && item->m_Holder == holder) {
            item->m_Holder = nullptr;

            if (item->m_Canvas) {
                item->m_Canvas->removeFromParent();
            }
        }
    }

    holder->m_Children = std::move(list);
}

/* Gives Yoga the style of a box, as a child of |parent| : one of its blocks or items, or an atom of its text */
void DisplayTree::layout(DisplayNode *box, DisplayNode *parent, int itemOf)
{
    const DisplayStyle &style = *box->m_Style;
    CanvasHandler *canvas     = this->canvasOf(box);

    if (!canvas) {
        return;
    }

    const DisplayLayouts *layouts = style.layouts.get();
    const bool replaced = box->m_HasIntrinsic;
    const int which = layouts && layouts->node(itemOf, replaced) ? itemOf : DisplayStyle::kInBlock;
    const bool another = box->m_ItemOf != itemOf;
    bool measured      = false;

    box->m_Dirty        = false;
    box->m_LayoutParent = parent;
    box->m_ItemOf       = itemOf;

    if (layouts && layouts->node(which, replaced)) {
        canvas->setLayoutFrom(layouts->node(which, replaced),
                              layouts->lengths());
    }

    if (replaced) {
        /* The size of what it shows, for the sides its style doesn't size */
        YGNodeRef node = canvas->getYogaNode();
        const YGValue width = YGNodeStyleGetWidth(node), height = YGNodeStyleGetHeight(node);
        const bool autoWidth  = width.unit != YGUnitPoint
                                && width.unit != YGUnitPercent
                                && width.unit != YGUnitCalc;
        const bool autoHeight = height.unit != YGUnitPoint
                                && height.unit != YGUnitPercent
                                && height.unit != YGUnitCalc;
        const bool outer = YGNodeStyleGetBoxSizing(node) == YGBoxSizingBorderBox;
        auto edge = [node](YGEdge at) {
            const YGValue padding = YGNodeStyleGetPadding(node, at);
            const float border    = YGNodeStyleGetBorder(node, at);

            return (padding.unit == YGUnitPoint ? padding.value : 0) + (std::isnan(border) ? 0 : border);
        };
        const float across = edge(YGEdgeLeft) + edge(YGEdgeRight), along = edge(YGEdgeTop) + edge(YGEdgeBottom);
        const float own = box->m_IntrinsicWidth, tall = box->m_IntrinsicHeight;

        /* What it has to show : the least a row or a column makes of it, unless its style says a minimum */
        YGNodeSetMinContentWidth(node, own + across);
        YGNodeSetMinContentHeight(node, tall + along);

        const bool hasRatio = !std::isnan(YGNodeStyleGetAspectRatio(node));
        /*
            A control can be stretched : by a flex container ("align-items"), or between its two sides when it's out of
            the flow. Not in a block, where it's as wide as what it shows. (an image is measured everywhere)
        */
        const bool free = !box->m_KeepsRatio && itemOf != DisplayStyle::kAtom
                          && (itemOf == DisplayStyle::kInFlex || YGNodeStyleGetPositionType(node) == YGPositionTypeAbsolute);

        const float styled = YGNodeStyleGetAspectRatio(node);
        const float ratio  = !box->m_KeepsRatio || own <= 0 || tall <= 0 ? 0
                             : styled > 0 ? styled
                                          : own / tall;

        if (ratio > 0 && (autoWidth || autoHeight)
            && canvas->setNaturalSize(own, styled > 0 ? own / ratio : tall,
                                      ratio)) {
            /* An image : the side it isn't given follows the other, and its limits keep its proportions (yoga_proportions.patch) */
            measured = true;

            YGNodeStyleSetAspectRatio(node, YGUndefined);
            YGNodeSetMinContentWidth(node, YGUndefined);
            YGNodeSetMinContentHeight(node, YGUndefined);

            if (itemOf == DisplayStyle::kInBlock) {
                /* A block doesn't stretch it */
                YGNodeStyleSetAlignSelf(node, YGAlignFlexStart);
            }
        } else if (box->m_KeepsRatio && autoWidth != autoHeight && own > 0
                   && tall > 0) {
            /* An image that is given one of its sizes : the other follows */
            const YGValue given = autoWidth ? height : width;

            if (given.unit == YGUnitPoint && !hasRatio) {
                /* In pixels : the proportions are the ones of what is inside its paddings and its borders */
                if (autoHeight) {
                    YGNodeStyleSetHeight(node, std::max(given.value - (outer ? across : 0), 0.f) * tall / own + (outer ? along : 0));
                } else {
                    YGNodeStyleSetWidth(node, std::max(given.value - (outer ? along : 0), 0.f) * own / tall + (outer ? across : 0));
                }
            } else if (!hasRatio) {
                YGNodeStyleSetAspectRatio(node, own / tall);
            }
        } else if (free && (autoWidth || autoHeight)
                   && canvas->setNaturalSize(own, tall)) {
            /* Yoga asks for it, or stretches it : a size in its style would never be */
            measured = true;
        } else {
            if (autoWidth) {
                YGNodeStyleSetWidth(node, own + (outer ? across : 0));
            }

            if (autoHeight) {
                YGNodeStyleSetHeight(node, tall + (outer ? along : 0));
            }
        }
    } else {
        YGNodeSetMinContentWidth(canvas->getYogaNode(), YGUndefined);
        YGNodeSetMinContentHeight(canvas->getYogaNode(), YGUndefined);
    }

    if (!measured) {
        canvas->clearNaturalSize();
    }

    /* What it is in its parent is another thing : who has its canvas may lay something of it out */
    if (box->m_Foreign && another) {
        this->report(box);
    }

    if (box->m_Away) {
        this->sizeAway(box);
    }

    if (itemOf == DisplayStyle::kAtom) {
        /* Where its text put it */
        YGNodeStyleSetPosition(canvas->getYogaNode(), YGEdgeLeft, box->m_AtomLeft);
        YGNodeStyleSetPosition(canvas->getYogaNode(), YGEdgeTop, box->m_AtomTop);
    }

    /* What isn't made of its children has nothing to scroll */
    this->setScrolls(box, style.scrollX && !box->m_Leaf, style.scrollY && !box->m_Leaf);
    canvas->setOverscroll(style.overscrollX, style.overscrollY);
}
// }}}

// {{{ DisplayTree : after the layout
/* How far under its top the baseline of a box is : the one of its first line of text, -1 without any */
float DisplayTree::baselineOf(DisplayNode *box)
{
    if (box->m_Own) {
        skia::textlayout::Paragraph *paragraph = box->m_Own->m_Paragraph->get();

        return box->m_Canvas->getInsets().top + (paragraph ? paragraph->getAlphabeticBaseline() : 0);
    }

    for (DisplayItem *item : box->m_Children) {
        if (!item->m_Canvas) {
            continue;
        }

        if (item->m_IsRun) {
            skia::textlayout::Paragraph *paragraph = static_cast<DisplayRun *>(item)->m_Paragraph->get();

            return Laid(item->m_Canvas->getComputedTop()) + (paragraph ? paragraph->getAlphabeticBaseline() : 0);
        }

        DisplayNode *child = static_cast<DisplayNode *>(item);

        if (child->m_OutOfFlow) {
            continue;
        }

        const float baseline = this->baselineOf(child);

        if (baseline >= 0) {
            return Laid(item->m_Canvas->getComputedTop()) + baseline;
        }
    }

    return -1;
}

bool DisplayTree::place()
{
    if (!m_Host || !m_Root) {
        return false;
    }

    /* The bars once the texts have their lines, which say how much there is to scroll */
    if (this->placeAtoms()) {
        return true;
    }

    this->holdEnds();
    this->holdAnchors(true);

    return (!m_Longs.empty() && this->placeRows()) || this->placeScrolls();
}

/* The atoms of the texts get the place their text kept for them */
bool DisplayTree::placeAtoms()
{

    /* Another width : the lines of the texts are others */
    const float width = Laid(m_Host->getComputedWidth()), height = Laid(m_Host->getComputedHeight());

    if (width != m_HostWidth || height != m_HostHeight) {
        m_HostWidth  = width;
        m_HostHeight = height;
        m_Moved      = true;
    }

    if (!m_Moved || m_Atomic.empty()) {
        m_Moved = false;

        return false;
    }

    bool again = false;

    m_Passes++;

    for (DisplayRun *run : std::vector<DisplayRun *>(m_Atomic.begin(), m_Atomic.end())) {
        CanvasHandler *leaf = run->m_Leaf;

        if (!leaf || !this->displayed(run->m_Owner)) {
            continue;
        }

        bool resized = false;

        for (DisplayNode *atom : run->m_Atoms) {
            CanvasHandler *canvas = atom->m_Canvas;

            if (!canvas || !atom->m_Style) {
                continue;
            }

            const DisplayStyle &style = *atom->m_Style;
            const float atomWidth  = Laid(canvas->getComputedWidth()) + style.atomWidth;
            const float atomHeight = Laid(canvas->getComputedHeight()) + style.atomHeight;
            float baseline = style.atomAlign == Paragraph::Align::kBaseline ? this->baselineOf(atom) : -1;

            /* Without text, its bottom is on the line */
            baseline = baseline < 0 ? atomHeight : baseline + style.atomTop;

            if (atomWidth != atom->m_AtomWidth || atomHeight != atom->m_AtomHeight
                || baseline != atom->m_AtomBaseline) {
                atom->m_AtomWidth    = atomWidth;
                atom->m_AtomHeight   = atomHeight;
                atom->m_AtomBaseline = baseline;
                resized              = true;
            }
        }

        if (resized) {
            this->build(run);
            leaf->setMeasure(run->m_Paragraph);

            leaf->invalidate();
            again = true;
            continue;
        }

        run->m_Paragraph->layout(Laid(leaf->getComputedWidth()));

        if (run->m_Paragraph->revision() != run->m_Revision) {
            skia::textlayout::Paragraph *paragraph = run->m_Paragraph->get();
            std::vector<TextBox> places;

            if (paragraph) {
                places = paragraph->getRectsForPlaceholders();
            }

            run->m_Revision = run->m_Paragraph->revision();

            for (size_t i = 0; i < run->m_Atoms.size() && i < places.size(); i++) {
                DisplayNode *atom = run->m_Atoms[i];
                const float left = roundf(places[i].rect.left()), top = roundf(places[i].rect.top());

                if ((left != atom->m_AtomLeft || top != atom->m_AtomTop) && atom->m_Canvas) {
                    atom->m_AtomLeft = left;
                    atom->m_AtomTop  = top;
                    YGNodeStyleSetPosition(atom->m_Canvas->getYogaNode(), YGEdgeLeft, left);
                    YGNodeStyleSetPosition(atom->m_Canvas->getYogaNode(), YGEdgeTop, top);
                    again = true;
                }
            }
        }
    }

    if (!again) {
        m_Moved     = false;
        m_Unsettled = 0;
    } else if (m_Passes >= 4) {
        /* Atoms in atoms in atoms : the next frame goes on, unless it never ends */
        if (++m_Unsettled > 8) {
            m_Moved     = false;
            m_Unsettled = 0;
        } else {
            m_Context->requestFrame();
        }
    }

    return again;
}
// }}}

// {{{ DisplayTree : what is at a point
/* The span of |run| whose text is at a point of its canvas, null when none is */
DisplayNode *DisplayTree::spanAt(DisplayRun *run, float x, float y)
{
    if (run->m_Spans.empty() || !run->m_Leaf) {
        return nullptr;
    }

    if (run->m_Self) {
        const CanvasHandler::Insets insets = run->m_Leaf->getInsets();

        x -= insets.left;
        y -= insets.top;
    }

    skia::textlayout::Paragraph *paragraph = TextInBox(run);

    if (!paragraph) {
        return nullptr;
    }

    /* The closest place between two characters : the point is in the one before or the one after */
    const size_t offset = paragraph->getGlyphPositionAtCoordinate(x, y).position;
    size_t start = 0, end = 0;
    SkRect bounds;
    bool rtl = false, found = false;

    for (size_t i = offset > 0 ? offset - 1 : 0; i <= offset && !found; i++) {
        found = run->m_Paragraph->cluster(i, &start, &end, &bounds, &rtl) && x >= bounds.left()
                && x < bounds.right() && y >= bounds.top() && y < bounds.bottom();
    }

    if (!found) {
        return nullptr;
    }

    for (const DisplayRun::Span &span : run->m_Spans) {
        if (start >= span.start && start < span.end) {
            return span.node;
        }
    }

    return nullptr;
}

/* What the mouse finds : visible, and not "pointer-events: none", said by the node or by the closest that says */
bool DisplayTree::HasPointer(const DisplayNode *node)
{
    if (node->m_Style && node->m_Style->hidden) {
        return false;
    }

    for (; node; node = node->m_Parent) {
        if (node->m_Style && node->m_Style->pointer >= 0) {
            return node->m_Style->pointer != 0;
        }
    }

    return true;
}

/* The mouse is on the text of |span|, in |box| : the closest of the two, or of the spans between them, that it finds */
static DisplayNode *PointerIn(DisplayNode *span, DisplayNode *box)
{
    for (DisplayNode *node = span; node && node != box; node = node->parent()) {
        if (DisplayTree::HasPointer(node)) {
            return node;
        }
    }

    return DisplayTree::HasPointer(box) ? box : nullptr;
}

DisplayNode *DisplayTree::hit(DisplayItem *item, float x, float y)
{
    CanvasHandler *canvas = item->m_Canvas;

    /* What is transparent is there (opacity: 0), what isn't visible isn't (visibility: hidden) but what it has can be */
    if (!canvas || canvas->isHidden()) {
        return nullptr;
    }

    if (!canvas->undoTransform(&x, &y)) {
        return nullptr;
    }

    const float left = canvas->getPropLeftAbsolute(), top = canvas->getPropTopAbsolute();
    const bool inside = x >= left && x < left + Laid(canvas->getComputedWidth()) && y >= top
                        && y < top + Laid(canvas->getComputedHeight());

    /* What is out of a canvas that clips isn't there */
    if (!inside && !canvas->canOverflow()) {
        return nullptr;
    }

    /* The last one is over the others */
    for (auto child = item->m_Children.rbegin(); child != item->m_Children.rend(); ++child) {
        if (DisplayNode *found = this->hit(*child, x, y)) {
            return found;
        }
    }

    if (!inside) {
        return nullptr;
    }

    if (item->m_IsRun) {
        DisplayRun *run   = static_cast<DisplayRun *>(item);
        CanvasHandler *leaf = run->m_Leaf;
        DisplayNode *span = leaf ? this->spanAt(run, x - leaf->getPropLeftAbsolute(), y - leaf->getPropTopAbsolute())
                                 : nullptr;

        return PointerIn(span, run->m_Owner);
    }

    DisplayNode *box = static_cast<DisplayNode *>(item);

    return PointerIn(box->m_Own ? this->spanAt(box->m_Own, x - left, y - top) : nullptr, box);
}

DisplayNode *DisplayTree::nodeAt(float x, float y)
{
    /* (|m_Host| is in a canvas that can have a transform) */
    return m_Root && m_Host && m_Host->windowToLayout(&x, &y) ? this->hit(m_Root, x, y) : nullptr;
}
// }}}

} // namespace Graphics
} // namespace Nidium
