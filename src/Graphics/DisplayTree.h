/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_displaytree_h__
#define graphics_displaytree_h__

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include <yoga/Yoga.h>

#include "Graphics/Paragraph.h"

/*
    What is displayed, made from a tree of nodes : an interface as a document
    describes one. An element has a style, a text is a string ; the tree makes
    the boxes of CSS of them : the canvases (each one a box, see BoxContext)
    that Yoga lays out, and the paragraphs of the text that is between two
    blocks. It's what the DOM of nidium displays with, and knows nothing of
    it : an application gives it nodes and styles of its own.

    The boxes are the ones of CSS on the flexbox of Yoga : a block is a
    column, a flex container is one, text and inline boxes between two
    blocks are one paragraph (a run). An inline box that is only text is a
    span of the paragraph it's in, without a canvas ; the other inline boxes
    (inline-block...) are atoms : a place kept in the paragraph, where their
    canvas is put once the lines are known.
*/

namespace Nidium {
namespace Frontend {
class Context;
}
namespace Graphics {

class CanvasHandler;
class DisplayNode;
class DisplayTree;
struct BoxStyle;
struct DisplayRun;
struct DisplayPen;

/*
    What the tree needs of the style of an element. It isn't changed once it
    was given to a node : the same one is shared by all the elements that have
    this style.
*/
struct DisplayStyle
{
    enum Display : uint8_t
    {
        kBlock,
        kFlex,
        kInline,
        kInlineBlock,
        kInlineFlex,
        kContents
    };

    enum Transform : uint8_t
    {
        kNoTransform,
        kUppercase,
        kLowercase,
        kCapitalize
    };

    /* What a box is in its parent : one of its blocks, an atom of its text, an item of a flex container */
    enum Item
    {
        kInBlock = 0,
        kAtom    = 1,
        kInFlex  = 2
    };

    /* The lines drawn on a text (text-decoration) : 1 under it, 2 over it, 4 through it */
    struct Lines
    {
        uint8_t lines = 0;
        uint32_t color = 0;
        skia::textlayout::TextDecorationStyle kind = skia::textlayout::TextDecorationStyle::kSolid;

        bool operator==(const Lines &other) const
        {
            return lines == other.lines && (lines == 0 || (color == other.color && kind == other.kind));
        }
    };

    DisplayStyle();
    ~DisplayStyle();

    DisplayStyle(const DisplayStyle &) = delete;
    DisplayStyle &operator=(const DisplayStyle &) = delete;

    Display display = kBlock;
    /* Absolutely positioned : placed by its layout, not a part of the text nor of the flow */
    bool outOfFlow = false;
    /* No padding, border, margin, nor anything painted but a color : inline, it can be a span of a text */
    bool plain = false;
    /* Its canvas can be the one of its text, when it only has text */
    bool ownsText = true;
    /* A flex container whose main axis is a row : its texts get narrower */
    bool row = false;
    bool scrollX = false, scrollY = false;
    float opacity = 1;

    /* The style of its Yoga node for each Item (null : the one of kInBlock), and whether it clips what it has */
    YGNodeRef layouts[3] = { nullptr, nullptr, nullptr };
    bool clips[3]        = { false, false, false };

    /* What it paints, null for nothing */
    std::shared_ptr<const BoxStyle> box;

    /* Its text */
    skia::textlayout::TextStyle text;
    /* Not visible : no line nor background is drawn on its text (whose color is transparent) */
    bool hidden = false;
    /* The lines it draws on its text and on the one of what it has */
    Lines lines;
    /* As a span : what is behind its text, and how far under its line it is */
    uint32_t background = 0;
    float shift         = 0;

    /* The paragraphs of its text */
    skia::textlayout::TextAlign align = skia::textlayout::TextAlign::kLeft;
    bool rtl                          = false;
    bool wrap                         = true;
    /* 0 : any number of lines. Otherwise what is left out ends with "…" */
    uint32_t maxLines = 0;

    /* White space : several are one, a new line is kept, lines aren't broken */
    bool collapse  = true;
    bool newlines  = false;
    bool nowrap    = false;
    Transform transform = kNoTransform;

    /* As an atom : its margins (top, left + right, top + bottom), and how it's placed in its line */
    float atomTop = 0, atomWidth = 0, atomHeight = 0;
    Paragraph::Align atomAlign = Paragraph::Align::kBaseline;

    bool isFlex() const
    {
        return display == kFlex || display == kInlineFlex;
    }

    bool isInlineLevel() const
    {
        return display == kInline || display == kInlineBlock || display == kInlineFlex;
    }

    /*
        The style of its text with these lines on it : as a span (with its
        background and its shift) or as the text of a box. The same object
        each time, which who uses it keeps : it can outlive the style.
    */
    std::shared_ptr<const skia::textlayout::TextStyle> textStyle(const Lines &lines, bool span) const;

    /* The lines of an element and the ones of what it's in : the text of its children has both */
    static Lines Merge(const Lines &outer, const Lines &own);

private:
    struct Variant
    {
        Lines lines;
        bool span;
        std::shared_ptr<const skia::textlayout::TextStyle> style;
    };

    mutable std::vector<Variant> m_Variants;
};

/* What is in the canvas of a box : another box, or the run of a text */
struct DisplayItem
{
    /* Nothing refers to it once it's gone : it's out of its holder, and what it held has none */
    virtual ~DisplayItem();

    CanvasHandler *m_Canvas = nullptr;
    /* The box, or the run, whose canvas has it */
    DisplayItem *m_Holder = nullptr;
    /* What its canvas has, in order */
    std::vector<DisplayItem *> m_Children;
    /* For DisplayTree::order() */
    uint32_t m_Stamp = 0, m_Moved = 0;
    bool m_IsRun     = false;
};

/*
    A node : an element, or a text. It doesn't own its children : who makes
    the nodes keeps them (the JS object of each, see JSDisplayNode).
*/
class DisplayNode : public DisplayItem
{
public:
    friend class DisplayTree;
    friend struct DisplayRun;

    enum Kind : uint8_t
    {
        kElement,
        kText
    };

    explicit DisplayNode(Kind kind);
    ~DisplayNode() override;

    Kind kind() const
    {
        return m_Kind;
    }

    DisplayNode *parent() const
    {
        return m_Parent;
    }

    DisplayNode *first() const
    {
        return m_First;
    }

    DisplayNode *last() const
    {
        return m_Last;
    }

    DisplayNode *previous() const
    {
        return m_Prev;
    }

    DisplayNode *next() const
    {
        return m_Next;
    }

    /* Before |ref|, a child of this node ; at the end when it's null. False for what would make a loop. */
    bool insertBefore(DisplayNode *child, DisplayNode *ref);
    void remove();

    const std::u16string &text() const
    {
        return m_Text;
    }

    void setText(std::u16string text);

    const std::shared_ptr<const DisplayStyle> &style() const
    {
        return m_Style;
    }

    /* Null : the element isn't displayed, nor what it has */
    void setStyle(std::shared_ptr<const DisplayStyle> style);

    /* An element that ends a line of the text it's in (<br>), and displays nothing else */
    void setLineBreak(bool lineBreak);

    bool isLineBreak() const
    {
        return m_LineBreak;
    }

    /* The tree it's in, null when it isn't in one */
    DisplayTree *tree() const;

    /* Its canvas, when it has one : not a span, nor what isn't displayed */
    CanvasHandler *canvas() const
    {
        return m_Canvas;
    }

    /* A part of the text of the box it's in */
    bool isSpan() const
    {
        return m_Span;
    }

    /*
        Where it is in the window, from the last layout : its canvas, or for
        a span what the lines of its text cover. False when it isn't
        displayed.
    */
    bool bounds(float *left, float *top, float *width, float *height);

    /* For who makes the nodes */
    void *m_UserData = nullptr;

private:
    /* What the style says of the box */
    void applyStyle();
    void unlink();

    /* It's displayed when what it's in is : an element that has a style, the root of a tree */
    bool hasBox() const
    {
        return m_Style != nullptr || m_Tree != nullptr;
    }

    Kind m_Kind;
    DisplayNode *m_Parent = nullptr, *m_First = nullptr, *m_Last = nullptr;
    DisplayNode *m_Prev = nullptr, *m_Next = nullptr;
    /* The root of a tree */
    DisplayTree *m_Tree = nullptr;

    std::u16string m_Text;
    std::shared_ptr<const DisplayStyle> m_Style;

    /* {{{ The box of an element */
    /* The runs of its text, and the one its canvas is the canvas of */
    std::vector<std::unique_ptr<DisplayRun>> m_Runs;
    DisplayRun *m_Own = nullptr;
    /* The run it's a span or an atom of */
    DisplayRun *m_PartOf = nullptr;
    /* The box whose child, item or atom its layout is the one of */
    DisplayNode *m_LayoutParent = nullptr;
    int8_t m_ItemOf             = -1;
    /* How it lays out what it has : DisplayStyle::kInBlock or kInFlex */
    uint8_t m_Mode = 0;

    bool m_LineBreak = false;
    bool m_InlineLevel = false, m_OutOfFlow = false;
    /* Inline, plain and in the flow : a span when it has no block inside */
    bool m_Inline = false;
    bool m_Span   = false;
    /* Its layout has to be given to its canvas */
    bool m_Dirty = true;
    /* What it has is to be looked at again */
    bool m_NeedSync = true;
    /* Where it is in the queue of its tree, -1 when it isn't there */
    int32_t m_Queued = -1;
    bool m_Scrolls  = false;
    float m_Opacity = 1;
    /* An atom : the size and the baseline its text keeps a place for, and where that place is */
    float m_AtomWidth = 0, m_AtomHeight = 0, m_AtomBaseline = 0;
    float m_AtomLeft = 0, m_AtomTop = 0;
    /* }}} */
};

/*
    The tree : new DisplayTree(canvas) displays what its root has in this
    canvas. flush() is called by the frame before the layout, place() after
    it (Frontend::Context::frame()).
*/
class DisplayTree
{
public:
    friend class DisplayNode;

    /* |root| is the node whose box is |host| : it has no style, and the tree doesn't own it */
    DisplayTree(CanvasHandler *host, DisplayNode *root, Frontend::Context *context);
    ~DisplayTree();

    DisplayNode *root() const
    {
        return m_Root;
    }

    /* The canvas is gone : nothing is displayed anymore */
    void hostIsGone();
    void rootIsGone();
    void runIsGone(DisplayRun *run)
    {
        m_Atomic.erase(run);
    }

    CanvasHandler *host() const
    {
        return m_Host;
    }

    /* The boxes of what changed are made again. False when there was nothing to do. */
    bool flush();

    /*
        After the layout : the atoms get the place their text kept for
        them. True when one moved or changed its size : the layout has to be
        computed again.
    */
    bool place();

    /* The node that displays what is at this point of the window (a span included), null for none */
    DisplayNode *nodeAt(float x, float y);

    /* The paragraphs made since the tree exists, for tests : a text that didn't change isn't made again */
    uint64_t paragraphsBuilt() const
    {
        return m_Built;
    }

private:
    /* The children of |box| have to be looked at again, by the box that has its text when it's a part of one */
    static void Restructure(DisplayNode *box);
    /* The box isn't displayed anymore, nor the ones inside */
    static void Drop(DisplayNode *box);
    /* Gives the canvas of a box what it paints : its style and its text */
    static void Paints(DisplayNode *box);
    static void Detach(DisplayItem *item);
    void queue(DisplayNode *box);
    /* |box| came in the tree, with what it has */
    void attached(DisplayNode *box);
    void clear();

    void syncChildren(DisplayNode *box);
    bool collect(DisplayNode *parent, DisplayPen &pen, bool top, const DisplayStyle::Lines &lines);
    void addText(DisplayPen &pen, const std::u16string &data, const DisplayStyle &style);
    void endRun(DisplayPen &pen);
    void build(DisplayRun *run);
    void settle(DisplayRun *run, int shrink);
    void disown(DisplayNode *box);
    void dropRun(DisplayRun *run);
    void toSpan(DisplayNode *box);
    void order(DisplayItem *holder, std::vector<DisplayItem *> list);
    void layout(DisplayNode *box, DisplayNode *parent, int itemOf);
    DisplayNode *hit(DisplayItem *item, float x, float y);
    DisplayNode *spanAt(DisplayRun *run, float x, float y);

    CanvasHandler *canvasOf(DisplayNode *box);
    CanvasHandler *newCanvas();
    float baselineOf(DisplayNode *box);
    bool displayed(const DisplayNode *box) const;

    /* |box| isn't in the tree anymore, nor what it has */
    void detached(DisplayNode *box);

    CanvasHandler *m_Host;
    DisplayNode *m_Root;
    Frontend::Context *m_Context;

    std::vector<DisplayNode *> m_Queue;
    /* The runs that have atoms, placed after the layout */
    std::unordered_set<DisplayRun *> m_Atomic;
    bool m_Moved       = false;
    int m_Passes       = 0;
    int m_Unsettled    = 0;
    uint32_t m_Stamp   = 0;
    uint64_t m_Built   = 0;
    float m_HostWidth = -1, m_HostHeight = -1;
};

} // namespace Graphics
} // namespace Nidium

#endif
