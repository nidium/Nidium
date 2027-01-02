/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_displaytree_h__
#define graphics_displaytree_h__

#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <yoga/Yoga.h>

#include "Graphics/BoxLayers.h"
#include "Graphics/DisplayScroll.h"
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

typedef struct _ape_timer_t ape_timer_t;

struct NstyloTiming;

namespace Nidium {
namespace Frontend {
class Context;
}
namespace Graphics {

class CanvasHandler;
class DisplayNode;
/* What the layout gave : nothing, before the first one */
inline float Laid(float value)
{
    return std::isnan(value) ? 0 : value;
}

class DisplayTree;
struct BoxStyle;
class SkiaContext;
struct DisplayRun;
struct DisplayPen;

/*
    The style of the Yoga node of a box, for each thing it can be in its parent (DisplayStyle::Item).
    Shared by the styles that lay a box out the same way.
*/
class DisplayLayouts
{
public:
    DisplayLayouts() = default;
    ~DisplayLayouts();

    DisplayLayouts(const DisplayLayouts &) = delete;
    DisplayLayouts &operator=(const DisplayLayouts &) = delete;

    /*
        Null when there is none for this item. |replaced| : for an element that has a size of its own (an
        image, a control), which has a width and a height even when it's inline.
    */
    YGNodeConstRef node(int item, bool replaced = false) const;

    /* |node| is owned from now on */
    void set(int item, YGNodeRef node);

    /* Makes the node of an item the first time it's asked : most styles are only one thing */
    std::function<YGNodeRef(int item,
                            bool replaced,
                            std::shared_ptr<const MathLengths> *kept)>
        make;

    /* What their lengths need, for who copies one of the nodes. Null for most */
    const std::shared_ptr<const MathLengths> &lengths() const
    {
        return m_Lengths;
    }

private:
    /* The three items, then the same for a replaced element */
    mutable YGNodeRef m_Nodes[6] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };
    mutable bool m_Made[6]       = { false, false, false, false, false, false };
    mutable std::shared_ptr<const MathLengths> m_Lengths;
};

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

    /* One that only moves or fades : what it has is shared, with what was made of it (DisplayStyleFromComputed()) */
    DisplayStyle(const DisplayStyle &) = default;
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
    /* As an item of a flex container : after the ones that have less, laid out and drawn */
    int order = 0;
    bool scrollX = false, scrollY = false;
    /* As a long list, or one of its rows : what it has is made wherever it is (DisplayRows.cpp) */
    bool whole    = false;
    /* What it scrolls, or is a part of, isn't kept in place by it when something above changes : overflow-anchor */
    bool noAnchor = false;
    /* What it does at the ends of what it scrolls : overscroll-behavior */
    CanvasHandler::Overscroll overscrollX = CanvasHandler::kOverscroll_Auto, overscrollY = CanvasHandler::kOverscroll_Auto;
    float opacity = 1;
    /* How its box is moved, scaled and turned once laid out */
    StyleTransform matrix;
    /* A press on the box drags the window (1), doesn't (0), or does what its parent says (-1) : app-region */
    int8_t drag = -1;
    /* The mouse finds it (1), or what is under it (0), or does what its parent says (-1) : pointer-events */
    int8_t pointer = -1;
    /* It's drawn from a texture while it moves (KeptTextures) : will-change: transform */
    bool kept = false;
    /* The style of its Yoga node for each Item (none : the one of kInBlock) */
    std::shared_ptr<const DisplayLayouts> layouts;

    /* What it paints, null for nothing */
    std::shared_ptr<const BoxStyle> box;
    /* Where the image of the node is put, if it has one (DisplayNode::setImage()) */
    BoxContent content;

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
    /* A word that is longer than its line, and whether a box can be narrower than it (overflow-wrap, word-break) */
    skia::textlayout::WordBreaking words
        = skia::textlayout::WordBreaking::kOverflow;
    bool keepsWords = true;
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
        while it's one of the last that were asked, which who uses it
        keeps : it can outlive the style.
    */
    std::shared_ptr<const skia::textlayout::TextStyle> textStyle(const Lines &lines, bool span, float opacity = 1) const;

    /*
        The text of this style is the one of |other| : every member about text above is copied, and the
        objects textStyle() gives are the same ones. sameText() tells two styles that were made so.
    */
    void shareText(const DisplayStyle &other);

    bool sameText(const DisplayStyle &other) const
    {
        return m_Variants == other.m_Variants;
    }

    /* The lines of an element and the ones of what it's in : the text of its children has both */
    static Lines Merge(const Lines &outer, const Lines &own);

    /* What it paints without its background (the one of the window is the one of an element), null for nothing */
    std::shared_ptr<const BoxStyle> bareBox() const;

private:
    struct Variant
    {
        Lines lines;
        bool span;
        /* Of a span : they are the ones of each style, not of the text they share */
        uint32_t background;
        /* Of a span too, with the ones it's in : it has no canvas to be transparent */
        float opacity;
        std::shared_ptr<const skia::textlayout::TextStyle> style;
    };

    /* The last ones : a color that is animated makes one at each frame */
    static constexpr size_t kMostVariants = 16;

    std::shared_ptr<std::vector<Variant>> m_Variants;
    mutable std::shared_ptr<const BoxStyle> m_Bare;
    mutable bool m_HasBare = false;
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

    /*
        Null : the element isn't displayed, nor what it has. |told| : who draws its box, when it isn't the tree,
        is told (DisplayTree::takeChanged()), which a box that only moves doesn't need.
    */
    void setStyle(std::shared_ptr<const DisplayStyle> style, bool told = true);

    /* An element that ends a line of the text it's in (<br>), and displays nothing else */
    void setLineBreak(bool lineBreak);

    /*
        {{{ A box that is the business of who made the node : a canvas of its own (painted by a script, with
        any context) is the box of the element, in place of the one the tree makes and paints. What the
        element has is displayed in it as in any box, and its tree tells when its style or what it is in
        its parent changes (DisplayTree::takeChanged()).
    */
    /* Null : the tree makes its box again. The canvas isn't owned : it has to tell when it goes (canvasIsGone()). */
    void setCanvas(CanvasHandler *canvas);
    void canvasIsGone();

    /* {{{ For who paints this canvas : what its style paints of the box, then an image where object-fit puts it */
    void paintBox(SkiaContext *skia) const;
    void paintContent(SkiaContext *skia, std::shared_ptr<const BoxImage> image) const;
    /* Its background alone, in a rectangle of this size at the origin : the window has the one of the root element */
    void paintBackground(SkiaContext *skia, float width, float height) const;
    bool hasBackground() const;
    /* }}} */

    /* Its style is told as the one of a foreign box is (DisplayTree::takeChanged()) */
    void setTold(bool told)
    {
        m_Told = told;
    }

    /*
        The size of what a replaced element shows (an image, a control), for the sides its style doesn't
        size. |ratio| : it keeps its proportions when one side is given.
    */
    void setIntrinsicSize(float width, float height, bool ratio);
    void clearIntrinsicSize();

    /*
        The image it shows in its box, over what its style paints, where object-fit and object-position put
        it. Null for none. Its size is told apart (setIntrinsicSize()).
    */
    void setImage(std::shared_ptr<const BoxImage> image);

    /* Changes each time the element is given another style (one that only places a box a script draws isn't another) */
    uint32_t styleSerial() const
    {
        return m_StyleSerial;
    }
    /* }}} */

    /* An element that isn't made of what it has (a field, an image) : its children aren't displayed */
    void setLeaf(bool leaf);
    /* Its background isn't painted : it's the one of the window */
    void setNoBackground(bool none);

    /*
        {{{ An element whose tree computes its style (DisplayTree::adopt()) : what the selectors of its
        stylesheets read. Nothing for the other nodes.
    */
    bool isStyled() const
    {
        return m_Owner != nullptr;
    }

    void setId(const std::string &id);
    void setClasses(const std::string &classes);
    void setNamespace(const std::string &ns);
    /* Null : the element doesn't have the attribute anymore. "style" is what it declares itself. */
    void setAttribute(const std::string &name, const std::string *value);
    /* A state a pseudo-class asks for : "hover", "focus", "checked"... */
    void setState(const std::string &name, bool on);
    /* The computed value of a property, as CSS writes it : empty for an element that isn't styled */
    /* |pseudo| : of one of its pseudo-elements, by its name without colons ("before") */
    std::string computed(const std::string &property, const std::string &pseudo = std::string(),
                         bool displayed = false) const;
    /* An animation a script asks for (Element.animate()), then its time, null to stop it : false when
       the node doesn't have it. |id| isn't 0. */
    bool animate(uint32_t id, const std::string &css, const std::string &easing, const NstyloTiming &timing);
    bool timeAnimation(uint32_t id, const NstyloTiming *timing);
    /*
        Selectors, asked to the engine that styles : for an element a tree styles, and for the root of a
        tree (what is under it). 1, 0, or -1 for a text that isn't a selector ; 0 for any other node.
    */
    int matches(const std::string &selector) const;
    /* The closest element that matches, from this one up, in |found| */
    int closest(const std::string &selector, DisplayNode **found) const;
    /* The elements under this node that match, in the order of the tree : only the first unless |all| */
    int query(const std::string &selector, bool all, std::vector<DisplayNode *> *found) const;
    /* }}} */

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
    /* What it covers, from the corner of the canvas it's shown in (shownIn()) : the box, or the text of a span */
    bool area(SkRect *rect);
    /* The canvas it's displayed by, whose transforms are its own : bounds() is before them */
    CanvasHandler *shownIn() const;

    /* A text of a box (a run), as it was laid out : for who looks at what is displayed (tests, tools) */
    struct RunInfo
    {
        /* Its canvas, in the window */
        float left, top, width, height;
        /* Where its text starts, in the window : after the padding when the canvas is the one of the box */
        float textLeft, textTop;
        float textHeight;
        size_t lines;
        /* It has more lines than it may show */
        bool truncated;
        /* Where its atoms are in the text : left, top, width and height of each */
        std::vector<float> placeholders;
    };

    /*
        {{{ What it scrolls (DisplayScroll.cpp) : an element whose style says it does, and the root of a tree
        whose canvas does
    */
    enum Align : uint8_t
    {
        kNearest,
        kStart,
        kCenter,
        kEnd
    };

    bool scrolls() const;
    /*
        Before a script reads the place or the size of something in a row that isn't made : it's made and laid out now
    */
    void makeNow(bool itself = false);
    /* All the rows of the long lists it has, for good : before it's captured, wherever it is */
    void makeRows();
    /*
        Before a script reads how much it scrolls, or where it is (|position|) : what changed since the last frame
        is laid out, a few times per frame at most
    */
    void layOutNow(bool position);
    /* The same before it reads the size of its box, which is the one of now every time */
    void sizeNow();
    /* The same before it reads a place in the window, which is the one of now every time */
    void placeNow();
    /*
        Where it was laid out, from the inside of the borders of |from| (null, or one it isn't in : from the corner of
        what the tree displays), without the transforms and the scrolls. False when it isn't displayed.
    */
    bool offset(const DisplayNode *from, SkRect *rect);
    void scrollPosition(double *left, double *top) const;
    /* Null : as it is. Kept in its limits after the next layout. */
    void scrollTo(const double *left, const double *top);
    /* The size of its box inside its borders, or |content| : of what it has, when that is more */
    void innerSize(bool content, float *width, float *height) const;
    /*
        The boxes that scroll around it are scrolled so that it's seen, where |block| (vertically) and |inlines|
        say : kNearest is just enough. From the last layout : false when it has no place yet.
    */
    bool scrollIntoView(Align block, Align inlines, float margin);
    /* The wheel over the canvas it was given is for what this canvas shows */
    void setKeepsWheel(bool keeps);
    /* }}} */

    /* The texts of a box, in the order of the document : none for what has no box */
    std::vector<RunInfo> runs();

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
    bool m_Leaf = false, m_NoBackground = false;
    /* {{{ DisplayRows.cpp */
    /* Its children are the rows of a long list */
    bool m_Long = false;
    /* ... which are all made from now on : a script read what several of them have */
    bool m_NoWait = false;
    /* A row far from what is seen : what it has isn't made. Its height is guessed, and it was just made. */
    bool m_Away = false, m_Guessed = false, m_Fresh = false;
    /* What it's in is scrolled so that it doesn't move (DisplayScroll::anchor) */
    bool m_Anchor = false;
    float m_LastHeight = NAN;
    /* }}} */
    /* Its canvas is one it was given, and isn't its to delete */
    bool m_Foreign = false;
    bool m_Told = false;
    std::shared_ptr<const BoxStyle> boxStyle() const;
    /* In the list of what changed of its tree */
    bool m_Reported = false;
    bool m_HasIntrinsic = false, m_KeepsRatio = false;
    std::shared_ptr<const BoxImage> m_Image;
    float m_IntrinsicWidth = 0, m_IntrinsicHeight = 0;
    uint32_t m_StyleSerial = 0;

    /* The tree that computes its style, its number there, the key of the style it was given and its states */
    DisplayTree *m_Owner  = nullptr;
    uint32_t m_StyleIndex = UINT32_MAX;
    DisplayTree *styledBy(uint32_t *index, bool orRoot) const;
    uint64_t m_StyleKey   = 0;
    uint64_t m_States     = 0;
    /* One of its children is a text that isn't empty (":empty") */
    bool m_HasText = false;
    bool m_InlineLevel = false, m_OutOfFlow = false;
    /* Inline, plain and in the flow : a span when it has no block inside */
    bool m_Inline = false;
    bool m_Span   = false;
    /* Its layout has to be given to its canvas */
    bool m_Dirty = true;
    /* What it has is to be looked at again */
    bool m_NeedSync = true;
    /* Where it is in the queue of its tree, -1 when it isn't there, kWithParent once left to its parent, that is */
    int32_t m_Queued = -1;
    static constexpr int32_t kWithParent = -2;
    /* Its canvas scrolls what it has, and what is known of that : kept while it isn't displayed */
    bool m_Scrolls = false;
    std::unique_ptr<DisplayScroll> m_Scroll;
    float m_Opacity = 1;
    /* The transform of a transition that runs without a style, in place of the one of its style */
    std::unique_ptr<StyleTransform> m_Moving;
    uint32_t m_MoveStamp = 0;
    /* Gives its canvas the transform it has */
    void applyTransform();
    void applyOpacity(float opacity);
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
    static bool HasPointer(const DisplayNode *node);

    /*
        {{{ Styles : the tree computes the ones of its elements itself, from stylesheets (with Stylo,
        see Binding/StyloLibrary.h and ComputedDisplayStyle.h), instead of being given them
    */
    struct Sheet
    {
        /* One of the user agent : its rules come before the ones of the author */
        bool userAgent = false;
        /* Where it comes from : what its @import and its url() are relative to */
        std::string url;
        /* The media queries it's for, empty for all */
        std::string media;
        /* The number of a sheet of the same kind it goes before, 0 : after the others */
        uint32_t before = 0;
        /* Gives the text of a sheet it imports, by its URL : false for one that can't be read. Without it they are ignored. */
        std::function<bool(const std::string &url, std::string *text)> importer;
    };
    /* A stylesheet : its number, 0 when the tree can't style */
    uint32_t addSheet(const std::string &css, const Sheet &sheet);
    /* The sheet with this number isn't applied anymore */
    void removeSheet(uint32_t sheet);
    /* The sheets of the author are forgotten */
    void clearSheets();
    /* Whether media queries are true of the window now */
    bool mediaMatches(const std::string &query);
    /* Whether a condition of @supports is true */
    static bool Supports(const std::string &condition);
    /* The value of a property in declarations ("margin: 1px 2px" has a "margin-top"), "" when they don't say */
    static std::string Declared(const std::string &declarations, const std::string &property);
    /* The names of the longhands of CSS, one per line, or of the ones |property| sets */
    static std::string Longhands(const std::string &property = "");
    /* An element named |name| is styled by this tree from now on */
    void adopt(DisplayNode *node, const std::string &name);
    /*
        |node| holds nodes that aren't displayed and isn't an element : another document, or a fragment. For the
        selectors, which are asked about what it has.
    */
    void adoptHolder(DisplayNode *node, bool document);

    bool styles() const
    {
        return m_Styler != nullptr;
    }
    /* }}} */

    /*
        The elements whose box is the business of who made them (a canvas of their own, or
        DisplayNode::setTold()) and whose style, or what they are in their parent, changed since the last call
    */
    std::vector<DisplayNode *> takeChanged();

    /* What happened to a CSS transition (nstylo_take_transition()) */
    struct Transition
    {
        DisplayNode *node;
        uint32_t step;
        double elapsed;
        std::string property;
    };
    std::vector<Transition> takeTransitions();

    /* Does a transition, or what is told of one, need a frame. |time| : nanoseconds, of Utils::GetTick() */
    bool needsFrame(uint64_t time);
    /* When it doesn't : in how many nanoseconds one will, UINT64_MAX when none waits */
    uint64_t nextFrame(uint64_t time) const;

    /* Seconds : the time of the transitions and of the animations, now */
    double now() const;

    /* The pictures of the backgrounds that no style had yet, as they are named : who has the tree loads them */
    std::vector<std::string> takePictures()
    {
        return std::exchange(m_Asked, {});
    }

    /* The boxes that have it are painted again */
    void setPicture(const std::string &url, std::shared_ptr<const BoxImage> image);

    /* The boxes that were scrolled since the last call, the root of the tree included */
    std::vector<DisplayNode *> takeScrolled();

    /*
        What the mouse does to the bars of the boxes that scroll : one comes under it, its thumb is dragged, a
        press beside it scrolls by nearly what is seen. The box whose bar took the event : nothing else is to
        get it. Null for none.
    */
    enum BarEvent : uint8_t
    {
        kMove,
        kPress,
        kRelease,
        kWheel,
        /* Any other one of a button (a double click) */
        kOther,
        /* The mouse left the window */
        kLeave
    };
    DisplayNode *barEvent(BarEvent type, float x, float y, int button);

    /* A bar, as it's shown : for tests */
    struct BarInfo
    {
        float opacity, top, size, left, offset, width, height;
        bool wide;
    };
    static bool BarInfoOf(const DisplayNode *box, BarInfo *info);

    void requestFrame();

    /* These families (in lower case) have other fonts : the texts whose style names one are made again */
    void fontsChanged(const std::vector<std::string> &families);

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
    static void ForgetLayoutParent(DisplayNode *box);
    /* Gives the canvas of a box what it paints : its style and its text */
    static void Paints(DisplayNode *box);
    static void Detach(DisplayItem *item);
    /* What the style of a box says of its canvas, besides its layout and what it paints */
    static void Styles(DisplayNode *box);
    /* What the canvas of the box has goes out of it : put back when the box is looked at again */
    static void EmptyBox(DisplayNode *box);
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

    /* {{{ DisplayScroll.cpp */
    struct Bar
    {
        /* Of the box */
        float height = 0;
        /* Its thumb, how far it goes, and how far the box scrolls */
        float top = 0, size = 0, room = 0, range = 0;
    };

    void follow(DisplayNode *box);
    void unfollow(DisplayNode *box);
    void followHost();
    void overscrollHost();
    static void KeepScroll(DisplayNode *box);
    void setScrolls(DisplayNode *box, bool horizontal, bool vertical);
    bool placeScrolls();
    static bool BarOf(const DisplayNode *box, Bar *bar);
    void paintBar(DisplayNode *box);
    bool showBar(DisplayNode *box);
    void overBar(DisplayNode *box);
    DisplayNode *laneAt(float x, float y);
    static int FadeBars(void *arg);
    void stopBars();

    /* The boxes that scroll and are displayed */
    std::vector<DisplayNode *> m_Scrollers;
    /* The one whose bar the mouse is over, and the one whose bar was pressed : its thumb, or beside it */
    DisplayNode *m_BarOver = nullptr;
    struct
    {
        DisplayNode *box = nullptr;
        bool thumb       = false;
        float y          = 0;
        double top       = 0;
    } m_BarDrag;
    /* The buttons that were pressed out of a bar */
    uint32_t m_Pressed      = 0;
    ape_timer_t *m_BarTimer = nullptr;
    /* }}} */

    bool placeAtoms();

    /* {{{ DisplayRows.cpp */
    struct LongList
    {
        DisplayNode *box;
        /* The rows whose height was guessed, once made : all of them, and the ones that look alike (KindOf()) */
        struct Measured
        {
            double count = 0, height = 0, text = 0, textHeight = 0, textText = 0;
            /* What it was when the rows that are away were last given a height from it */
            double used = 0;

            void add(double height, double text);
            float guess(double text) const;
        };
        Measured all;
        std::unordered_map<uint64_t, Measured> kinds;
        /* Where it was scrolled when the far ones were put away */
        float swept = 0;
        /* The rows that were made because a script read something of them, since a walk */
        int asked          = 0;
        uint64_t askedWalk = 0;
        /* What the heights were measured for */
        float width = NAN;
    };

    void considerRows(DisplayNode *box);
    static bool MayWait(const DisplayNode *row);
    void sizeAway(DisplayNode *row);
    static uint64_t KindOf(const DisplayNode *row);
    static size_t TextOf(const DisplayNode *row);
    static void Wake(DisplayNode *row);
    /* Its canvas is gone : another one is a row that waits only if its list says so again */
    static void NotAway(DisplayNode *row)
    {
        row->m_Away = row->m_Guessed = row->m_Fresh = false;
    }
    void wakeAll(DisplayNode *box);
    void putAway(DisplayNode *row);
    void forgetRows(DisplayNode *box);
    bool placeRows();
    /* What a row that isn't made has isn't what it was : nor its height */
    static void Stale(DisplayNode *changed);
    void holdEnds();
    /* {{{ DisplayScroll.cpp : what is seen doesn't move when something above it changes */
    static float TopIn(const DisplayNode *box, const DisplayNode *node);
    static void SetAnchor(DisplayNode *box, DisplayNode *anchor);
    void forgetAnchor(DisplayNode *anchor);
    static DisplayNode *AnchorOf(const DisplayNode *box);
    void holdAnchors(bool choose);
    /* }}} */
    /* Lays out what changed, out of a frame. False when it can't be now : the layout is the one of the last frame. */
    /* |always| : however many times it was in this frame */
    bool layOut(bool always = false);
    void layOutAll();
    /* The walk after which it was, and how many times */
    uint64_t m_LaidWalk = UINT64_MAX;
    int m_LaidCount     = 0;

    std::vector<LongList> m_Longs;
    /* }}} */

    /* |box| isn't in the tree anymore, nor what it has */
    void detached(DisplayNode *box);
    void report(DisplayNode *box);
    std::vector<DisplayNode *> m_Changed;

    /* The pictures the styles have, by their URL */
    void pictures(const DisplayStyle &style);
    std::unordered_map<std::string, std::weak_ptr<BoxPicture>> m_Pictures;
    std::vector<std::string> m_Asked;

    struct Styler;

    void useStyles();
    void syncViewport();
    /* Styles what changed, and gives each element that has another style its DisplayStyle. False when nothing was styled. */
    bool styleFlush();
    /* |node| was put in its parent, is about to be taken out of it, is gone */
    void styleLinked(DisplayNode *node);
    void styleUnlinked(DisplayNode *node);
    void styleGone(DisplayNode *node);
    static void UpdateHasText(DisplayNode *parent);

    std::unique_ptr<Styler> m_Styler;
    /* Seconds : what the transitions are at, and when one moves next */
    double m_Time           = 0;
    double m_NextTransition = INFINITY;
    std::vector<Transition> m_Transitions;
    void followTransitions();
    /* Can what the element |index| is animated by be seen ? And one of all of them ? */
    bool shows(uint32_t index);
    bool anyShows();
    /* The last one that did */
    uint32_t m_Shows = 0;
    /* Whose boxes are moved or faded by a transition, without another style */
    std::vector<DisplayNode *> m_Moves;
    uint32_t m_MoveStamp = 0;
    void move();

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
