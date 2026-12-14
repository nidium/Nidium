/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/DisplayTree.h"

#include <algorithm>
#include <cmath>

#include "Frontend/Context.h"
#include "Graphics/BoxContext.h"
#include "Graphics/CanvasHandler.h"

using namespace skia::textlayout;

/*
    This is what Display does in src/Embed/dom/display.js (update(),
    syncChildren(), collect(), endRun(), settle(), order(), layout(),
    place()), with the same boxes, runs, spans and atoms : the two are
    compared, so what one does the other has to do.
*/

namespace Nidium {
namespace Graphics {

// {{{ DisplayStyle
DisplayStyle::DisplayStyle() : text(Paragraph::DefaultStyle())
{
}

DisplayStyle::~DisplayStyle()
{
    for (YGNodeRef node : layouts) {
        if (node) {
            YGNodeFree(node);
        }
    }
}

std::shared_ptr<const TextStyle> DisplayStyle::textStyle(const Lines &asked, bool span) const
{
    const Lines drawn = hidden ? Lines() : asked;

    for (const Variant &variant : m_Variants) {
        if (variant.span == span && variant.lines == drawn) {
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

    if (span && !hidden && SkColorGetA(background) != 0) {
        SkPaint paint;

        paint.setColor(background);
        style->setBackgroundPaint(paint);
    }

    if (span && shift != 0) {
        style->setBaselineShift(shift);
    }

    m_Variants.push_back({ drawn, span, style });

    return style;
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
    }

    ~DisplayRun() override
    {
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
}

DisplayNode::~DisplayNode()
{
    if (m_Tree) {
        m_Tree->rootIsGone();
    }

    this->unlink();

    while (m_First) {
        m_First->unlink();
    }

    if (m_PartOf) {
        m_PartOf->forget(this);
    }

    m_Own = nullptr;
    m_Runs.clear();

    /* The canvas of the root is the one the tree was given */
    if (!m_Tree) {
        delete m_Canvas;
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

    DisplayTree::Restructure(this);

    return true;
}

void DisplayNode::setText(std::u16string text)
{
    if (m_Kind != kText || text == m_Text) {
        return;
    }

    m_Text = std::move(text);

    if (m_Parent) {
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

void DisplayNode::applyStyle()
{
    const DisplayStyle &style = *m_Style;

    m_InlineLevel = style.isInlineLevel();
    m_OutOfFlow   = style.outOfFlow;
    m_Inline      = style.display == DisplayStyle::kInline && !m_LineBreak && !m_OutOfFlow && style.plain;
    m_Mode        = style.isFlex() ? DisplayStyle::kInFlex : DisplayStyle::kInBlock;
    m_Dirty       = true;

    if (!m_Inline) {
        m_Span = false;
    }
}

void DisplayNode::setStyle(std::shared_ptr<const DisplayStyle> style)
{
    if (m_Kind != kElement || m_Tree || style == m_Style) {
        return;
    }

    const bool had = m_Style != nullptr, wasInlineLevel = m_InlineLevel, wasOutOfFlow = m_OutOfFlow;

    m_Style = std::move(style);

    if (!m_Style) {
        DisplayTree::Drop(this);

        if (m_Parent) {
            DisplayTree::Restructure(m_Parent);
        }

        return;
    }

    this->applyStyle();

    /* What is in the text of its parent, or was, changes that text */
    if (m_Parent && (!had || m_InlineLevel || wasInlineLevel || wasOutOfFlow != m_OutOfFlow)) {
        DisplayTree::Restructure(m_Parent);
    }

    if (m_Style->opacity != m_Opacity) {
        m_Opacity = m_Style->opacity;

        if (m_Canvas) {
            m_Canvas->setPropOpacity(m_Opacity);
        }
    }

    DisplayTree::Paints(this);

    /* The style of its text may be another one */
    m_NeedSync = true;

    if (DisplayTree *tree = this->tree()) {
        tree->queue(this);
    }
}

bool DisplayNode::bounds(float *left, float *top, float *width, float *height)
{
    DisplayTree *tree = this->tree();

    if (!tree || !tree->displayed(this)) {
        return false;
    }

    if (m_Canvas) {
        *left   = m_Canvas->getPropLeftAbsolute();
        *top    = m_Canvas->getPropTopAbsolute();
        *width  = m_Canvas->getComputedWidth();
        *height = m_Canvas->getComputedHeight();

        return !std::isnan(*width) && !std::isnan(*left);
    }

    DisplayRun *run = m_Span ? m_PartOf : nullptr;

    if (!run || !run->m_Leaf) {
        return false;
    }

    skia::textlayout::Paragraph *paragraph = run->m_Paragraph->get();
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

    *left   = run->m_Leaf->getPropLeftAbsolute() + insetLeft + all.left();
    *top    = run->m_Leaf->getPropTopAbsolute() + insetTop + all.top();
    *width  = all.width();
    *height = all.height();

    return true;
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

    if (m_Host) {
        m_Host->setDisplayTree(nullptr);
    }

    if (m_Root) {
        m_Root->m_Tree = nullptr;
    }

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
    /* What changed in it while it wasn't in the tree */
    if (box->m_Kind == DisplayNode::kElement && box->m_NeedSync) {
        this->queue(box);
    }

    for (DisplayNode *child = box->m_First; child; child = child->m_Next) {
        if (child->m_Kind == DisplayNode::kElement) {
            this->attached(child);
        }
    }
}

void DisplayTree::detached(DisplayNode *box)
{
    if (box->m_Queued >= 0) {
        m_Queue[box->m_Queued] = nullptr;
        box->m_Queued          = -1;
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

    box->m_Own = nullptr;
    box->m_Runs.clear();

    if (box->m_Holder) {
        Erase(box->m_Holder->m_Children, static_cast<DisplayItem *>(box));
        box->m_Holder = nullptr;
    }

    if (!box->m_Tree) {
        delete box->m_Canvas;
        box->m_Canvas = nullptr;
    }

    box->m_Children.clear();
    box->m_Span         = false;
    box->m_NeedSync     = true;
    box->m_Dirty        = true;
    box->m_LayoutParent = nullptr;
    box->m_ItemOf       = -1;
    box->m_Scrolls      = false;
}

void DisplayTree::Paints(DisplayNode *box)
{
    if (!box->m_Canvas || box->m_Tree) {
        return;
    }

    box->m_Canvas->setBox(box->m_Style ? box->m_Style->box : nullptr,
                          box->m_Own ? box->m_Own->m_Paragraph : nullptr);
}

bool DisplayTree::displayed(const DisplayNode *box) const
{
    for (const DisplayNode *node = box; node; node = node->m_Parent) {
        if (node == m_Root) {
            return m_Host != nullptr;
        }

        if (!node->m_Style) {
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

        Paints(box);
    }

    return box->m_Canvas;
}

bool DisplayTree::flush()
{
    if (m_Queue.empty()) {
        return false;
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

    this->collect(box, pen, true, style ? style->lines : DisplayStyle::Lines());
    this->endRun(pen);

    auto &runs = box->m_Runs;

    for (size_t i = pen.runs; i < runs.size(); i++) {
        this->dropRun(runs[i].get());
    }

    if (runs.size() > pen.runs) {
        runs.resize(pen.runs);
    }

    std::vector<DisplayItem *> &list = pen.list;
    DisplayRun *own                  = nullptr;

    /* A box that only has text is the canvas of that text */
    if (list.size() == 1 && list[0]->m_IsRun && !flex && style && style->ownsText) {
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
                const DisplayStyle::Lines inner = DisplayStyle::Merge(lines, child->m_Style->lines);

                pen.ops.push_back({ DisplayOp::kPush, child->m_Style->textStyle(inner, true), nullptr, {} });

                if (this->collect(child, pen, false, inner)) {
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
            if (child->m_NeedSync) {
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
        const DisplayStyle &style   = *owner->m_Style;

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
        const bool same = run->m_HasOps && DisplayOp::SameStyle(run->m_Base, base) && run->m_Align == style.align
                                && run->m_Rtl == style.rtl && run->m_Wrap == style.wrap
                                && run->m_MaxLines == style.maxLines && run->m_Ops == ops;

        if (same) {
            run->setParts(std::move(pen.spans), std::move(run->m_Atoms));
        } else {
            run->setParts(std::move(pen.spans), std::move(pen.atoms));
            run->m_Ops      = std::move(ops);
            run->m_HasOps   = true;
            run->m_Base     = std::move(base);
            run->m_Align    = style.align;
            run->m_Rtl      = style.rtl;
            run->m_Wrap     = style.wrap;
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

    if (run->m_Rtl) {
        style.setTextDirection(TextDirection::kRtl);
    }

    if (run->m_MaxLines > 0) {
        style.setMaxLines(run->m_MaxLines);
        style.setEllipsis(SkString("\xE2\x80\xA6"));
    }

    Paragraph *paragraph = run->m_Paragraph.get();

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

    run->m_Revision = -1;
    m_Built++;
}

/* The layout of what the tree makes of a run : the canvas of its text, and the one that has it with its atoms */
static YGNodeConstRef RunLayout(bool relative, int shrink)
{
    static YGNodeRef nodes[2][2] = { { nullptr, nullptr }, { nullptr, nullptr } };
    YGNodeRef &node = nodes[relative ? 1 : 0][shrink ? 1 : 0];

    if (!node) {
        node = YGNodeNewWithConfig(CanvasHandler::StandardLayoutConfig());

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
        leaf->setLayoutFrom(RunLayout(false, 0), false);
        run->m_Canvas = container;
        run->m_Shrink = -1;
    }

    if (run->m_Shrink != shrink) {
        run->m_Shrink = shrink;
        run->m_Canvas->setLayoutFrom(RunLayout(run->m_Canvas != leaf, shrink), false);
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
            canvas->addChild(child->m_Canvas);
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
    const int which           = style.layouts[itemOf] ? itemOf : DisplayStyle::kInBlock;

    box->m_Dirty        = false;
    box->m_LayoutParent = parent;
    box->m_ItemOf       = itemOf;

    if (style.layouts[which]) {
        canvas->setLayoutFrom(style.layouts[which], style.clips[which]);
    }

    if (itemOf == DisplayStyle::kAtom) {
        /* Where its text put it */
        YGNodeStyleSetPosition(canvas->getYogaNode(), YGEdgeLeft, box->m_AtomLeft);
        YGNodeStyleSetPosition(canvas->getYogaNode(), YGEdgeTop, box->m_AtomTop);
    }

    const bool scrolls = style.scrollX || style.scrollY;

    if (scrolls || box->m_Scrolls) {
        canvas->setScrollable(style.scrollX, style.scrollY);

        if (!scrolls) {
            canvas->setScrollTop(0);
            canvas->setScrollLeft(0);
        }

        box->m_Scrolls = scrolls;
    }
}
// }}}

// {{{ DisplayTree : after the layout
static float Laid(float value)
{
    return std::isnan(value) ? 0 : value;
}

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

    float width = Laid(run->m_Leaf->getComputedWidth());

    if (run->m_Self) {
        const CanvasHandler::Insets insets = run->m_Leaf->getInsets();

        x -= insets.left;
        y -= insets.top;
        width -= insets.left + insets.right;
    }

    run->m_Paragraph->layout(std::max(width, 0.f));

    skia::textlayout::Paragraph *paragraph = run->m_Paragraph->get();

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

DisplayNode *DisplayTree::hit(DisplayItem *item, float x, float y)
{
    CanvasHandler *canvas = item->m_Canvas;

    if (!canvas || canvas->isHidden() || canvas->getPropOpacity() == 0) {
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

        return span ? span : run->m_Owner;
    }

    DisplayNode *box = static_cast<DisplayNode *>(item);

    if (box->m_Own) {
        if (DisplayNode *span = this->spanAt(box->m_Own, x - left, y - top)) {
            return span;
        }
    }

    return box;
}

DisplayNode *DisplayTree::nodeAt(float x, float y)
{
    return m_Root && m_Host ? this->hit(m_Root, x, y) : nullptr;
}
// }}}

} // namespace Graphics
} // namespace Nidium
