/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_canvashandler_h__
#define graphics_canvashandler_h__

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <memory>
#include <vector>

#include "Binding/JSApi.h"
#include "Binding/JSInstancePtr.h"

#include "Core/Events.h"
#include "Frontend/InputHandler.h"
#include "Graphics/BackgroundEffect.h"
#include "Graphics/BoxLength.h"
#include "Graphics/Geometry.h"
#include "Graphics/ScrollBounce.h"
#include "Graphics/Transform.h"

#include <yoga/Yoga.h>

#ifndef NAN
static const unsigned long __nan[2] = {0xffffffff, 0x7fffffff};
#define NAN (*(const float *) __nan)
#endif


/*
    - Handle a canvas layer.
    - Agnostic to any renderer.
    - All size are in logical pixels (device ratio is handled by CanvasContext)
*/

namespace Nidium {
namespace Interface {
class UIInterface;
}
namespace Binding {
class JSCanvas;
class Canvas2DContext;
}
namespace Frontend {
struct FrameSection;
}
namespace Graphics {

class CanvasHandler;
class Paragraph;
class SkiaContext;
class CanvasContext;
class BoxContext;
class DisplayNode;
class Animation;
class AnimatedSetter;
struct AnimatedTrack;
class DisplayTree;
struct BoxStyle;
struct BoxContent;
struct Kept;
struct KeptTexture;
class KeptTextures;

/*
    One canvas of the list of a frame. Or, with |section|, all the ones a walk found in |handler|, itself with them, which are what
    this one would find (Frontend::FrameSection).
*/
struct ComposeContext
{
    CanvasHandler *handler;
    float left;
    float top;
    double opacity;
    bool   needClip;
    Rect   clip;
    /* What it's drawn in, null when neither it nor its parents have a transform */
    const TransformScope *scope;
    /* The translucent canvas it's in, or is, an index of Context::m_Groups (-1 : none). |opacity| is without its own */
    int group;
    /* In what moves as a whole (Context::movesAsOne()) : what clips it there, without what is around */
    bool whole;
    bool clippedInside;
    Rect inside;
    /* It's drawn from this texture, with all it has (KeptTextures). |left| and |top| are its corner then, without its coating */
    const KeptTexture *kept = nullptr;
    /* In one that is kept : its record isn't put in a texture of its own, which would be left as soon as something moves */
    bool inKept = false;
    Frontend::FrameSection *section = nullptr;
};

struct LayerizeContext
{
    CanvasHandler *m_Layer;
    float m_pLeft;
    float m_pTop;
    /* The translucent canvas around, see ComposeContext::group */
    int m_Group;
    Rect *m_Clip;
    const TransformScope *m_Scope;
    /*
        What moves as a whole is walked with what is out of the clip too : it's drawn once, whatever shows of it. Only
        what clips in it counts, if something does.
    */
    bool m_Whole         = false;
    bool m_ClippedInside = false;
    Rect m_Inside        = {};
    /* See ComposeContext::inKept */
    bool m_InKept = false;

    void reset()
    {
        m_Layer      = NULL;
        m_pLeft      = 0.;
        m_pTop       = 0.;
        m_Group      = -1;
        m_Clip       = NULL;
        m_Scope      = nullptr;
        m_Whole      = m_ClippedInside = false;
        m_InKept                       = false;
    }
};

#define CANVAS_DEF_CLASS_PROPERTY(name, type, default_value, state) \
    CanvasProperty<type> p_##name{default_value}; \
    virtual void setProp##name(type value) { \
        this->p_##name.set(value); \
    } \
    virtual type getProp##name() { \
        return this->p_##name.get(); \
    }

/* A property whose computed value is kept too : the place and the size */
#define CANVAS_DEF_CLASS_COMPUTED_PROPERTY(name, type, default_value, state) \
    CanvasComputedProperty<type> p_##name{default_value}; \
    virtual void setProp##name(type value) { \
        this->p_##name.set(value); \
    } \
    virtual type getProp##name() { \
        return this->p_##name.get(); \
    }

#define CANVAS_DEF_CLASS_CARDINAL_PROPERTY(name, type, default_value, state) \
    CANVAS_DEF_CLASS_PROPERTY(name##Top, type, default_value, state) \
    CANVAS_DEF_CLASS_PROPERTY(name##Right, type, default_value, state) \
    CANVAS_DEF_CLASS_PROPERTY(name##Bottom, type, default_value, state) \
    CANVAS_DEF_CLASS_PROPERTY(name##Left, type, default_value, state)

#define CANVAS_DEF_PROP_YOGA_SETTER(name, position) \
    void setProp##name##position(float val) override \
    { \
        p_##name##position.set(val); \
        if (p_##name##position.isPercentageValue()) { \
            YGNodeStyleSet##name##Percent(m_YogaRef, YGEdge##position, isnan(val) ? YGUndefined : val); \
        } else { \
            YGNodeStyleSet##name(m_YogaRef, YGEdge##position, isnan(val) ? YGUndefined : val); \
        } \
    }

#define CANVAS_DEF_PROP_YOGA_SETTER_POSITION(position) \
    void setProp##position(float val) override \
    { \
        p_##position.set(val); \
        if (p_##position.isPercentageValue()) { \
            YGNodeStyleSetPositionPercent(m_YogaRef, YGEdge##position, isnan(val) ? YGUndefined : val); \
        } else { \
            YGNodeStyleSetPosition(m_YogaRef, YGEdge##position, isnan(val) ? YGUndefined : val); \
        } \
    }

#define CANVAS_DEF_PROP_CARDINAL_YOGA_SETTER(name) \
    CANVAS_DEF_PROP_YOGA_SETTER(name, Top) \
    CANVAS_DEF_PROP_YOGA_SETTER(name, Right) \
    CANVAS_DEF_PROP_YOGA_SETTER(name, Bottom) \
    CANVAS_DEF_PROP_YOGA_SETTER(name, Left)


class CanvasHandlerBase
{
public:
    /*
        What was asked for a property of the layout (Yoga has it too, as what it computes
        with) : a value, and whether it's a percentage. 8 bytes for a float : a canvas has
        22 of them (they were 40 bytes each until December 2026, with a name, a pointer to
        the canvas and a state nothing read).
    */
    template <typename T>
    class CanvasProperty
    {
    public:
        static constexpr float kUndefined_Value  = NAN;

        explicit CanvasProperty(T val) : m_Value(val) {}

        inline T get() const {
            return m_Value;
        }

        inline operator T() const {
            return get();
        }

        inline void set(T val) {
            m_Value = val;
        }

        inline CanvasProperty<T> &operator=(const T& val) {
            set(val);
            return *this;
        }

        void setIsPercentageValue(bool val) {
            m_IsPercentage = val;
        }

        bool isPercentageValue() const {
            return m_IsPercentage;
        }
    private:
        T m_Value;
        bool m_IsPercentage = false;
    };

    /*
        The same, with what was computed of it at the last frame ("cached") : the place of
        the canvas in the window, its size
    */
    template <typename T>
    class CanvasComputedProperty : public CanvasProperty<T>
    {
    public:
        explicit CanvasComputedProperty(T val) : CanvasProperty<T>(val), m_CachedValue(val) {}

        inline T getCachedValue() const {
            return m_CachedValue;
        }

        inline void setCachedValue(T val) {
            m_CachedValue = val;
        }

        inline CanvasComputedProperty<T> &operator=(const T& val) {
            this->set(val);
            return *this;
        }
    private:
        T m_CachedValue;
    };

    CANVAS_DEF_CLASS_PROPERTY(Right,        float, NAN, State::kDefault);
    CANVAS_DEF_CLASS_PROPERTY(Bottom,       float, NAN, State::kDefault);
    CANVAS_DEF_CLASS_COMPUTED_PROPERTY(Top,    float, NAN, State::kDefault);
    CANVAS_DEF_CLASS_COMPUTED_PROPERTY(Left,   float, NAN, State::kDefault);
    CANVAS_DEF_CLASS_COMPUTED_PROPERTY(Width,  float, NAN, State::kDefault);
    CANVAS_DEF_CLASS_COMPUTED_PROPERTY(Height, float, NAN, State::kDefault);
    CANVAS_DEF_CLASS_PROPERTY(MinWidth,     float, NAN, State::kDefault);
    CANVAS_DEF_CLASS_PROPERTY(MinHeight,    float, NAN, State::kDefault);
    CANVAS_DEF_CLASS_PROPERTY(MaxWidth,     float, NAN, State::kDefault);
    CANVAS_DEF_CLASS_PROPERTY(MaxHeight,    float, NAN, State::kDefault);
    CANVAS_DEF_CLASS_PROPERTY(Coating,      float, 0,   State::kDefault);
    CANVAS_DEF_CLASS_PROPERTY(Display,      bool, true, State::kDefault);
    CANVAS_DEF_CLASS_PROPERTY(Opacity,      float, 1.0, State::kDefault);
    CANVAS_DEF_CLASS_CARDINAL_PROPERTY(Margin,   float, NAN, State::kDefault);
    CANVAS_DEF_CLASS_CARDINAL_PROPERTY(Padding,  float, NAN, State::kDefault);
};


// {{{ CanvasHandler
class CanvasHandler : public CanvasHandlerBase, public Core::Events
{
public:
    friend class SkiaContext;
    friend class Animation;
    friend class AnimatedSetter;
    friend class KeptTextures;
    friend class Nidium::Frontend::Context;
    friend class Binding::JSCanvas;
    friend class Binding::Canvas2DContext;

    static const uint8_t EventID = 1;


    enum Flags
    {
        kDrag_Flag = 1 << 0
    };

    enum EventsChangedProperty
    {
        kContentHeight_Changed,
        kContentWidth_Changed
    };

    enum Events
    {
        RESIZE_EVENT = 1,
        LOADED_EVENT,
        CHANGE_EVENT,
        MOUSE_EVENT,
        SCROLL_EVENT,
        PAINT_EVENT,
        MOUNT_EVENT,
        CONTEXTLOST_EVENT,
        /* WEBGL_lose_context : the events of WebGL, see WebGLContext::loseContext() */
        WEBGLCONTEXTLOST_EVENT,
        WEBGLCONTEXTRESTORED_EVENT,
        /* A 2D context whose surface was lost with the GPU has another one, empty */
        CONTEXTRESTORED_EVENT
    };

    enum Position
    {
        POSITION_FRONT,
        POSITION_BACK
    };

    enum COORD_POSITION
    {
        COORD_RELATIVE,
        COORD_ABSOLUTE,
        COORD_FIXED,
        COORD_DEFAULT
    };

    enum Visibility
    {
        CANVAS_VISIBILITY_VISIBLE,
        CANVAS_VISIBILITY_HIDDEN
    };


    CanvasContext *m_Context;
    /*
        The JS object of its JSCanvas, for who keeps the canvas alive to trace
        (its parent, its context) : the m_Instance of the JSCanvas is weak.
        Traced by the JSCanvas too, the engine drops a reference nobody traces.
    */
    JSHeap<v8::Object> m_JsObj;
    /*
        The JSCanvas of this canvas, null for one that has none (the canvases of a
        display tree) : JSCanvas::LiveObject() is what JS is given of a canvas
    */
    Binding::JSCanvas *m_JsCanvas = nullptr;

    struct
    {
        /* On a pixel of the display, which isn't always a whole point */
        double scrollTop;
        double scrollLeft;
        int width, height;
    } m_Content;

    CanvasContext *getContext() const
    {
        return m_Context;
    }

    inline float getPropLeftAbsolute()
    {
        this->place();

        return p_Left.getCachedValue();
    }

    inline float getPropTopAbsolute()
    {
        this->place();

        return p_Top.getCachedValue();
    }

    float getTopScrolled()
    {
        float top = getPropTop();
        if (m_CoordPosition == COORD_RELATIVE && m_Parent != NULL) {
            top -= m_Parent->shownScroll(true);
        }

        return top;
    }

    float getLeftScrolled()
    {
        float left = getPropLeft();
        if (m_CoordPosition == COORD_RELATIVE && m_Parent != NULL) {
            left -= m_Parent->shownScroll(false);
        }
        return left;
    }

    /*
        Get the real dimensions computed by Yoga, that are on the pixels of the display (half points with a ratio of 2)
    */
    bool getDimensions(float *width, float *height,
        float *left = nullptr, float *top = nullptr,
        float *aleft = nullptr, float *atop = nullptr)
    {
        *width = YGNodeLayoutGetWidth(m_YogaRef);
        *height = YGNodeLayoutGetHeight(m_YogaRef);

        if (isnan(*width) || isnan(*height)) {
            return false;
        }

        if (left) {
            *left = YGNodeLayoutGetLeft(m_YogaRef);
            if (isnan(*left)) {
                return false;
            }
        }

        if (top) {
            *top = YGNodeLayoutGetTop(m_YogaRef);
            if (isnan(*top)) {
                return false;
            }
        }

        if (aleft || atop) {
            this->place();
        }

        if (aleft) {
            *aleft = p_Left.getCachedValue();
        }

        if (atop) {
            *atop = p_Top.getCachedValue();
        }

        return true;
    }

    inline float getComputedTop() const {
        return YGNodeLayoutGetTop(m_YogaRef);
    }

    inline float getComputedLeft() const {
        return YGNodeLayoutGetLeft(m_YogaRef);
    }

    inline float getComputedWidth() const {
        return YGNodeLayoutGetWidth(m_YogaRef);
    }

    inline float getComputedHeight() const {
        return YGNodeLayoutGetHeight(m_YogaRef);
    }

    inline float getComputedAbsoluteLeft()
    {
        this->place();

        return p_Left.getCachedValue();
    }

    inline float getComputedAbsoluteTop()
    {
        this->place();

        return p_Top.getCachedValue();
    }

    Frontend::Context *getNidiumContext() const
    {
        return m_NidiumContext;
    }

    CANVAS_DEF_PROP_CARDINAL_YOGA_SETTER(Padding);
    CANVAS_DEF_PROP_CARDINAL_YOGA_SETTER(Margin);
    CANVAS_DEF_PROP_YOGA_SETTER_POSITION(Top);
    CANVAS_DEF_PROP_YOGA_SETTER_POSITION(Right);
    CANVAS_DEF_PROP_YOGA_SETTER_POSITION(Bottom);
    CANVAS_DEF_PROP_YOGA_SETTER_POSITION(Left);

    void setPropDisplay(bool state) override
    {
        p_Display.set(state);
        this->changed();

        YGNodeStyleSetDisplay(m_YogaRef, state ? YGDisplayFlex : YGDisplayNone);
    }

    void setOverflow(bool state) {
        if (state != m_Overflow) {
            this->spilled();
        }

        m_Overflow = state;
        /* TODO: We should set YGOverflowScroll only if the view is scrollable */
        YGNodeStyleSetOverflow(m_YogaRef, state ? YGOverflowScroll : YGOverflowHidden);
    }

    /* What is out of the canvas isn't drawn : unlike setOverflow(), the style given to Yoga is left as it is */
    void setClipsContent(bool clips) {
        if (clips == m_Overflow) {
            this->spilled();
        }

        m_Overflow = !clips;
    }

    bool canOverflow() const {
        return m_Overflow;
    }

    /*
        The size of the canvas is the one its text needs, for the width the
        layout gives it : Yoga asks while it lays the tree out (a canvas
        measured this way can't have children). Null : sized by its style.
    */
    void setMeasure(std::shared_ptr<Paragraph> paragraph);

    /*
        The size of what it shows (a control), for the sides its style leaves to the layout, which can stretch them.
        |ratio| : its width for a height of 1, for what keeps its proportions (an image) : one of its sides follows the
        other. 0 for what doesn't, which can't have children. False when Yoga can't ask for it : it has some, or a text
        gives its size.
    */
    bool setNaturalSize(float width, float height, float ratio = 0);
    void clearNaturalSize();
    /* A child is put in it : only what keeps its proportions can have some (the bitmap of a <canvas>) */
    void hasChild();
    SkSize getNaturalSize() const
    {
        return m_Natural;
    }

    float getNaturalRatio() const
    {
        return m_NaturalRatio;
    }

    Paragraph *getMeasure() const {
        return m_Measure.get();
    }

    void setPropCoating(float value) override;

    void setScale(double x, double y);

    void setId(const char *str);

    uint64_t getIdentifier(char **str = NULL)
    {
        if (str != NULL) {
            *str = m_Identifier.str;
        }

        return m_Identifier.idx;
    }

    void setAllowNegativeScroll(bool val)
    {
        m_AllowNegativeScroll = val;
    }

    bool getAllowNegativeScroll() const
    {
        return m_AllowNegativeScroll;
    }

    COORD_POSITION getPositioning() const
    {
        return m_CoordPosition;
    }

    CanvasHandler(float width,
                  float height,
                  Frontend::Context *nctx,
                  bool lazyLoad = false);

    virtual ~CanvasHandler();



    void setContext(CanvasContext *context);
    /* The canvas has no context anymore, and the context no canvas */
    void detachContext();

    /*
        The canvas is a box of CSS : it paints |style| and |text| (one of
        them can be null, both : it isn't a box anymore) without a script,
        and has no "paint" event. The text is inside its paddings and its
        borders. False for a canvas that has another context.
    */
    bool setBox(std::shared_ptr<const BoxStyle> style, std::shared_ptr<Paragraph> text,
                std::shared_ptr<const BoxContent> content = nullptr);
    /*
        For a canvas somebody else paints, which is the box of an element : the room around it this style
        draws in, and what is behind it (BoxStyle::effect), in its corners. Null : none anymore.
    */
    void wearBox(std::shared_ptr<const BoxStyle> style);

    /*
        What is drawn behind the canvas, whatever its context is (none included) : the window under it
        blurred, a shader... Null : nothing but what its box has (BoxStyle::effect)
    */
    void setBackgroundEffect(std::shared_ptr<BackgroundEffect> effect);
    /* The one that is drawn */
    const BackgroundEffect *getBackgroundEffect() const;
    /* Where it's drawn, in points from the corner of the canvas */
    SkRRect getBackgroundShape() const;

    /*
        What a <canvas> shows : it fills the inside of the box of its parent, whose rounded corners cut it as they do
        an image. innerShape() : what is left, in points from the corner of the canvas, empty when nothing is cut
    */
    void setInBox(bool in);
    /* Of the box of CSS this canvas is, for that : a box that paints nothing has them too */
    void setCorners(const BoxCorners &corners);
    SkRRect innerShape() const;

    BackgroundEffect::Backdrop &backdrop()
    {
        return m_Backdrop;
    }

    struct Insets
    {
        float top, right, bottom, left;
    };

    /* The paddings and the borders the layout gave, together */
    Insets getInsets() const;

    void setPropWidth(float width) override;
    void setPropHeight(float height) override;

    void setPropMinWidth(float width) override;
    void setPropMinHeight(float height) override;

    void setPropMaxWidth(float width) override;
    void setPropMaxHeight(float height) override;

    void setSize(float width, float height);
    void setPositioning(CanvasHandler::COORD_POSITION mode);
    void setScrollTop(double value);
    void setScrollLeft(double value);
    /* The place its properties and the ones of its parents say, which may not be the one of the last frame */
    void absolutePosition(double *left, double *top);
    /*
        Where it is in the window (the cached values of p_Left and p_Top), as
        the last walk would have placed it : the walk doesn't go into a
        canvas that is out of the clip with all it has (see m_InkKnown).
    */
    void place();
    /*
        Something that the layout doesn't tell changed where it, or what it
        has, can be drawn : the walk goes through its parents again. Not |inside| : it's
        another place for all of it, and what is in it is the same.
    */
    void spilled(bool inside = true);
    /* How far around its box something of it is drawn : a shadow, an effect behind it */
    float reach() const;
    /*
        Adds where it draws, with what it has, to |ink| (left, top, right,
        bottom, from the corner of its parent ; |left| and |top| : how far
        its parent scrolled it). False when it isn't known.
    */
    bool addInk(float left, float top, float ink[4]) const;
    /* Its "paint" event was listened to : what it shows can be drawn again */
    void setPaintListened(bool listened)
    {
        m_PaintListened = listened;
    }
    /*
        The surface of its context can go to another canvas when it isn't
        displayed : only if it can be painted again, a canvas drawn once
        would lose what it shows.
    */
    bool canGiveSurface() const
    {
        return m_PaintListened;
    }
    bool isOutOfBound();
    Rect getPlacedRect();
    Rect getViewport();
    /*
        Can something of it, or of what it has, show, in its place or on its way (|way| : the transforms of its style from
        the start to the end) ? True when it isn't known.
    */
    bool mayShow(const std::vector<StyleTransform> &way);
    /* Can |rect|, in its parent and in the places of the layout, show in the window : through the clips and the transforms */
    bool mayShowThrough(SkRect rect);
    Rect getVisibleRect();

    bool bringToFront();
    bool sendToBack();
    void addChild(CanvasHandler *insert,
                  CanvasHandler::Position position = POSITION_FRONT);

    void insertBefore(CanvasHandler *insert, CanvasHandler *ref);
    void insertAfter(CanvasHandler *insert, CanvasHandler *ref);

    int getContentWidth() const;
    int getContentHeight() const;
    void setHidden(bool val);
    /*
        Whether a press on the canvas drags the window (a window without title bar is moved
        from what the application says) : yes, no, or what its parent says. See
        Frontend::Context::isWindowDragAt().
    */
    enum WindowDrag {
        kWindowDrag_Inherit,
        kWindowDrag_Yes,
        kWindowDrag_No
    };

    void setWindowDrag(WindowDrag drag);
    WindowDrag getWindowDrag() const
    {
        return m_WindowDrag;
    }

    /*
        Whether the mouse and the fingers are for the canvas, or for what is under it (pointer-events in CSS) :
        yes, no, or what its parent says
    */
    enum PointerEvents {
        kPointerEvents_Inherit,
        kPointerEvents_Auto,
        kPointerEvents_None
    };

    /* (looked at by the walk that gives the events their canvas : nothing is drawn again) */
    void setPointerEvents(PointerEvents events)
    {
        m_PointerEvents = events;
    }
    bool getsPointer() const
    {
        const CanvasHandler *canvas = this;

        while (canvas->m_PointerEvents == kPointerEvents_Inherit && canvas->m_Parent) {
            canvas = canvas->m_Parent;
        }

        return canvas->m_PointerEvents != kPointerEvents_None;
    }

    bool isDisplayed() const;
    bool isHidden() const;
    bool hasAFixedAncestor() const;
    void setPropOpacity(float val) override;
    void setZoom(double val);

    const CanvasTransform &getTransform() const
    {
        static const CanvasTransform none;

        return m_Transform ? *m_Transform : none;
    }
    void setTransform(const CanvasTransform &transform);
    /* The canvas of the window has none */
    bool isTransformed() const
    {
        return m_Transform && m_Parent && !m_Transform->isIdentity();
    }
    /* From where the layout put it, with its corner at |left| and |top|, to where it shows in its parent */
    SkMatrix transformMatrix(float left, float top, float width, float height) const;
    /*
        A point of what its parent has, in what it has : both in the places of the layout. False when it has no
        size (a scale of 0)
    */
    bool undoTransform(float *x, float *y);
    /* The same, from the window : through all its parents */
    bool windowToLayout(float *x, float *y);
    /* The rectangle around where one of the layout is displayed : in |until|, one of its parents, or in the window */
    void layoutTo(const CanvasHandler *until, SkRect *rect);
    void removeFromParent(bool willBeAdopted = false);

    bool checkLoaded(bool async = false);

    /*
        Gives the surface of the canvas a size of its own, in pixels : the
        layout doesn't change it anymore, what is drawn has these pixels as
        units (not the points of the display) and the surface is stretched
        to the canvas when it's composed, as the bitmap of a <canvas> of
        HTML. Chosen before the canvas has a context (false otherwise).
    */
    bool setSurfaceSize(int width, int height);

    bool hasSurfaceSize() const
    {
        return m_SurfaceWidth > 0;
    }

    /* How many pixels of its surface a unit of the contexts of the canvas is */
    float getPixelRatio() const;
    /* Its context gets the size the layout gave, if it follows it */
    void fitContext();
    /* A point isn't a whole number of pixels (Windows : a scale of 125%, 150%...) */
    static bool HasFractionalPixels();
    /* The number of pixels the layouts are rounded to, for the boxes of CSS */
    static void SetLayoutRatio(float ratio);

    int m_SurfaceWidth  = 0;
    int m_SurfaceHeight = 0;

    /* The size the last layout was asked for, of the canvas it starts from */
    float m_LaidWidth  = NAN;
    float m_LaidHeight = NAN;

    void setCursor(int cursor);
    int getCursor();

    /*
        The configuration of Yoga for the boxes of CSS (setLayout()) : the
        layout of the specification, without what the other canvases keep
        of the old Yoga
    */
    static YGConfigRef LayoutConfig();

    /* The layout of a box of CSS, copied from a node that has it. Its overflow says whether what is out of the canvas is drawn */
    /* |lengths| : what the style of |from| has that Yoga doesn't know (DisplayLayouts::lengths()) */
    void setLayoutFrom(YGNodeConstRef from,
                       std::shared_ptr<const MathLengths> lengths = nullptr);

    YGNodeRef getYogaNode() const
    {
        return m_YogaRef;
    }

    /* The tree that displays its nodes in this canvas (new DisplayTree(canvas)), told when the canvas goes */
    void setDisplayTree(DisplayTree *tree)
    {
        m_DisplayTree = tree;
    }

    DisplayTree *getDisplayTree() const
    {
        return m_DisplayTree;
    }

    /* The node of a display tree whose box this canvas was given to be (DisplayNode::setCanvas()) */
    void setDisplayNode(DisplayNode *node)
    {
        m_DisplayNode = node;
    }

    double getScrollTop() const
    {
        return m_Content.scrollTop;
    }

    double getScrollLeft() const
    {
        return m_Content.scrollLeft;
    }

    bool isScrollable(bool vertical) const
    {
        return vertical ? m_ScrollableY : m_ScrollableX;
    }

    /* How far it can be scrolled, from what the last walk (or measureContent()) found of what it has */
    double getScrollRange(bool vertical) const;
    /* What it has is measured now, from the last layout : the walk does it at each frame, after that */
    void measureContent();

    /* How far what a canvas has goes : its size, its text, and its children with what follows them */
    struct ContentExtent
    {
        ContentExtent(const CanvasHandler *canvas, int width, int height);

        /* What isn't in the flow, or isn't shown, gives nothing to scroll */
        static bool Counts(const CanvasHandler *child);
        void add(CanvasHandler *child);

        int right, bottom;

    private:
        /* The padding and the border of a box of CSS */
        int m_EdgeRight = 0, m_EdgeBottom = 0;
    };

    void setContentExtent(const ContentExtent &content);

    /* The wheel over it is for what it shows : it scrolls nothing around it (the text of a field) */
    void setKeepsScroll(bool keeps)
    {
        m_KeepsScroll = keeps;
    }

    void setScrollable(bool x, bool y)
    {
        m_ScrollableX = x;
        m_ScrollableY = y;
    }

    /*
        What setLayout() says of a canvas placed by Yoga alone : fixed, it
        stays where it is when what its parent has is scrolled, and isn't a
        part of what is scrolled (the bar of a box that scrolls)
    */
    void setFixedInParent(bool fixed)
    {
        if (fixed != (m_CoordPosition == COORD_FIXED)) {
            this->spilled();
        }

        if (fixed) {
            m_CoordPosition = COORD_FIXED;
        } else if (m_CoordPosition == COORD_FIXED) {
            m_CoordPosition = COORD_DEFAULT;
        }
    }

    bool isScrollable() {
        // XXX : Broken with yoga update, needs to be updated once ready
        /*
        return (m_ScrollableX && this->getWidth() < this->getContentWidth(true))
                || (m_ScrollableY && this->getHeight() < this->getContentHeight(true));
        */

        return (m_ScrollableX || m_ScrollableY);
    }

    void scroll(double x, double y);
    /* True when scrolling by (x, y) would move it, along the axis that is scrolled the most */
    bool canScrollBy(double x, double y);
    /* Fires its scroll event, then scrolls unless a listener refused */
    void scrollFromEvent(Frontend::InputEvent *ev);
    void handleScroll(Frontend::InputEvent *ev);

    /* What it does at the ends of what it scrolls : overscroll-behavior (auto : what is around it may scroll instead) */
    enum Overscroll : uint8_t { kOverscroll_Auto, kOverscroll_Contain, kOverscroll_None };

    void setOverscroll(Overscroll horizontal, Overscroll vertical)
    {
        m_Overscroll[0] = horizontal;
        m_Overscroll[1] = vertical;
    }
    Overscroll getOverscroll(bool vertical) const
    {
        return m_Overscroll[vertical];
    }
    /* It goes past its ends, and comes back (ScrollBounce.cpp) */
    bool bounces(bool vertical) const;
    /* How far past them it's shown now */
    double getBounce(bool vertical) const;
    void stopBounce();
    /* What it scrolls is shown somewhere else */
    void bounceMoved();
    /* The fingers left */
    void releaseBounce();
    bool isBounceHeld() const
    {
        return m_Bounce && m_Bounce->isHeld();
    }
    /* For each frame, false once it's back */
    bool stepBounce(uint64_t now);

    void invalidate()
    {
        m_NeedPaint = true;
        this->touched();
    }

    /*
        What it draws, or where, is another : what keeps it in a texture is told, and the next frame goes through the canvases.
        spilled() and invalidate() do it
    */
    void touched();
    /* As touched(), for what isn't in the texture of a canvas that is kept : its parents have something else in them (see Section) */
    void changed();
    /*
        Another number each time a canvas is another, or the layout : the walk would find what it found when it's the same. What
        is drawn by a script in its context isn't in it, nor a background effect that has other uniforms : these are asked.
    */
    static uint64_t Changes()
    {
        return s_Changes;
    }
    /* A walk starts : what changes from now on is for the next one */
    static void StartWalk()
    {
        s_WalkedAt = s_Changes;
    }
    /* A box of CSS : only setBox() changes what it shows */
    bool isBox() const
    {
        return m_Box != nullptr;
    }

    CanvasHandler *getParent() const
    {
        return m_Parent;
    }

    CanvasHandler *getFirstChild() const
    {
        return m_Children;
    }
    CanvasHandler *getLastChild() const
    {
        return m_Last;
    }
    CanvasHandler *getNextSibling() const
    {
        return m_Next;
    }
    CanvasHandler *getPrevSibling() const
    {
        return m_Prev;
    }
    class Whole;
    void layerize(LayerizeContext &layerContext,
                  std::vector<ComposeContext> &compList,
                  uint64_t frame);
    /*
        It and what it has, out of the window (Capture, KeptTextures). |opacity| : the one of what it's in, when that isn't
        drawn as a whole. |which| : what is captured is drawn wherever it's placed, what is kept without its own opacity too
    */
    enum DrawTo { kDrawTo_Inside, kDrawTo_Captured, kDrawTo_Kept };
    void drawTo(SkCanvas *canvas,
                SkSurface *surface,
                float scale,
                float opacity,
                DrawTo which);

    /* It's drawn from a texture while it moves, see KeptTextures (will-change: transform) */
    void setKept(bool kept);

    /* {{{ What the window (layerize(), then Context::frame()) and a capture (drawTo()) both follow */
    /* Something of it, or of what it has, can show : wherever it's placed, and there */
    bool hasInk() const
    {
        return m_Visibility != CANVAS_VISIBILITY_HIDDEN && p_Opacity != 0.0;
    }
    bool isDrawn() const
    {
        return this->hasInk() && !this->isFlattened();
    }
    /* Its context and its text get the size the layout gave */
    void takeSize(float width, float height);
    /* The "paint" event, if it waits for one. It enters the JS */
    void paintIfNeeded();
    /*
        Is all that its record draws in its rectangle : it's not clipped to it then, which would smooth the edges of what is
        turned, or between two pixels, twice. |now| : or it's only known at the next frame, if the record is still
        this one (not for a canvas drawn at each frame)
    */
    bool drawsInside(const SkPicture *picture, bool now);
    /* Nothing of it can be seen, see there */
    bool isCovered() const;
    /* Where its image is drawn, in pixels from its corner (the one of its coating). |origin| : CanvasContext::Composed */
    SkRect imageRect(const SkImage *image, const SkIPoint &origin, float ratio) const;
    /* }}} */

    CanvasHandler *m_Parent;
    CanvasHandler *m_Children;

    CanvasHandler *m_Next;
    CanvasHandler *m_Prev;
    CanvasHandler *m_Last;

    void handleEvent(Frontend::InputEvent *ev);

    /* The canvas at the top where a point is, and the one just under it. |any| : only the first, whatever setPointerEvents() says */
    struct Hit
    {
        CanvasHandler *top = nullptr, *under = nullptr;
        bool any = false;
    };

    /*
        |x| and |y| are in the layout of its parent, |fromLeft| and |fromTop| where that one places it from, and |pointer| whether
        it has the mouse (setPointerEvents()). True once there is nothing left to find
    */
    bool hit(double x,
             double y,
             float fromLeft,
             float fromTop,
             bool pointer,
             Hit *found);

    uint32_t m_Flags;

    void computeLayoutPositions();

protected:
    void propertyChanged(EventsChangedProperty property);

private:
    /*
        Change the underlying context size (e.g. set the FBO size).
        Logical pixels
    */
    void deviceSetSize(float width, float height);
    /*
        Send a (sync) PAINT event.
        JSCanvas will fire a "paint" event immediatly.
    */
    void paint();
    void contextLost();

    void onInputEvent(Frontend::InputEvent *ev);
    void onDrag(Frontend::InputEvent *ev, CanvasHandler *target, bool end = false);
    void onDrop(Frontend::InputEvent *ev, CanvasHandler *droped);

    void checkDrag(Frontend::InputEvent *ev,
                   Graphics::CanvasHandler *drag);
    void checkDrop(Frontend::InputEvent *ev,
                   Graphics::CanvasHandler *drag);

    int32_t m_nChildren;
    COORD_POSITION m_CoordPosition;
    Visibility m_Visibility;

    double m_Zoom;

    double m_ScaleX, m_ScaleY;
    /* Most have none */
    std::unique_ptr<CanvasTransform> m_Transform;
    /* How many canvases have one : the point of an event is only worked out when there are */
    static int s_Transforms;
    static inline uint64_t s_Changes = 0;
    /* |s_Changes| when the last walk started */
    static inline uint64_t s_WalkedAt = 0;
    /*
        For a part of the list a walk found, that the next ones take as it is (Frontend::FrameSection) : what the last one was given (its
        place, its clip, 0 : unknown), and |s_Changes| then. The section is owned by what the window shows.
    */
    struct SectionSlot
    {
        uint64_t key   = 0;
        uint64_t keyAt = 0;
        /* It has what can't be in a section, until something changes */
        bool never = false;
        /* A script draws in it all the time : not tried before this walk */
        uint64_t from = 0;
        std::weak_ptr<Frontend::FrameSection> section;
        /* One where nothing shows, that isn't in the list */
        std::shared_ptr<Frontend::FrameSection> nothing;
    };
    /*
        Some of the many children of a canvas, one after the other : they are walked as if they were in a canvas of their own, so that
        the others are left as they are when one changes. Each of them has it.
    */
    struct Run
    {
        CanvasHandler *first = nullptr, *last = nullptr;
        int count          = 0;
        uint64_t changedAt = 0;
        /* Where the layout put them */
        uint64_t layout = 0;
        SectionSlot slot;
        /* What they gave to their parent at the last walk (addInk(), ContentExtent) */
        float ink[4]  = { 0, 0, 0, 0 };
        bool inkKnown = false;
        int right = 0, bottom = 0;
    };
    std::shared_ptr<Run> m_Run;
    /* Children without one, when there are enough of them : makeRuns() */
    bool m_RunsMissing = false;
    void makeRuns();
    /* A child is there, or won't be anymore */
    void joinRun(CanvasHandler *child);
    static void LeaveRun(CanvasHandler *child);
    /* Was one of them placed somewhere else, or something in it, since the last time */
    static bool HasOtherLayout(Run *run);
    /* How many canvases the last walk listed in it, and what it keeps when there are enough */
    uint32_t m_Listed = 0;
    std::unique_ptr<SectionSlot> m_Slot;
    /* |s_Changes| when something in it changed last */
    uint64_t m_ChangedAt = 0;
    class InSection;
    /* Nothing of it shows : a scale of 0 */
    bool isFlattened() const
    {
        return m_Transform && m_Parent && (m_Transform->scaleX == 0 || m_Transform->scaleY == 0
                                                     || m_Transform->style.isFlat());
    }
    /* Where the point of an event is from its corner */
    void layerPoint(const Frontend::InputEvent *ev, int64_t *x, int64_t *y);
    bool m_AllowNegativeScroll;
    /* What a scroll left that is less than a pixel of the display, added to the next one */
    double m_ScrollRestX = 0, m_ScrollRestY = 0;
    Overscroll m_Overscroll[2] = { kOverscroll_Auto, kOverscroll_Auto };
    std::unique_ptr<ScrollBounce> m_Bounce;
    /* When a gesture scrolled it last */
    uint64_t m_LastGesture = 0;
    /* Its momentum made it bounce : the rest of it scrolls nothing */
    bool m_MomentumSpent   = false;

    /* Where what it has is shown from : its position, and its bounce, on a pixel of the display */
    double shownScroll(bool vertical) const;
    void scrollByGesture(const Frontend::InputEvent *ev);

    Frontend::Context *m_NidiumContext;
    WindowDrag m_WindowDrag = kWindowDrag_Inherit;
    PointerEvents m_PointerEvents = kPointerEvents_Inherit;

    struct
    {
        uint64_t idx;
        char *str;
    } m_Identifier;

    void forgetId();

    void recursiveScale(double x, double y, double oldX, double oldY);


    bool m_Overflow;
    bool m_ScrollableX = false;
    bool m_ScrollableY = false;
    bool m_KeepsScroll = false;
    /*
        A box of CSS (laid out with setLayout()) : what it scrolls ends
        after its padding and its border, as its content starts after them
    */
    bool m_ContentHasEdges = false;
    /*
        How far out of its box something of it, or of what it has, is drawn
        (a shadow, a child that is bigger) : what the last walk that went
        through its children found (layerize()), until something that the
        layout doesn't tell changes in it (spilled()). The walk doesn't go
        into a canvas when all of this is out of the clip. Not known when a
        canvas it has is placed in the window, or zoomed.
    */
    bool m_InkKnown = false;
    /* Placed in the window, whatever its parents clip and scroll */
    bool isOutOfFlow() const
    {
        return m_CoordPosition == COORD_ABSOLUTE || m_CoordPosition == COORD_FIXED;
    }
    /* What it and what it has draw, from its corner. False when it isn't known, or after |budget| canvases. */
    bool inkOf(SkRect *ink, int *budget) const;
    /*
        Many children, each one under the one before : a walk that finds nothing changed (m_InkKnown) only goes to
        the ones that are near the clip, from the first it went to the last time. Null when it isn't so, and once a
        child came or went. m_RowsEnd is the first child that isn't one of them, m_RowsReach how far above and
        under its box one draws.
    */
    CanvasHandler *m_RowsFrom = nullptr, *m_RowsEnd = nullptr;
    float m_RowsReach = 0;
    void findRows();
    float m_InkLeft = 0, m_InkTop = 0, m_InkRight = 0, m_InkBottom = 0;
    /* Its last "paint" event had a listener : it can draw again what it shows (see canGiveSurface()) */
    bool m_PaintListened = false;
    /*
        When it was placed (Frontend::Context::getPlacement()), and what its
        children are placed from : where it is, and how far they are scrolled.
        The canvases the walk didn't go to are placed when their place is
        asked (place()).
    */
    uint64_t m_Placed = 0;
    float m_ChildrenLeft = 0, m_ChildrenTop = 0;
    float m_ChildrenScrollLeft = 0, m_ChildrenScrollTop = 0;
    bool m_Loaded;
    int m_Cursor;
    bool m_NeedPaint = true;
    /* Of a record drawn with a transform (its id) : is all it draws in the canvas, when it's known. For Context::frame() */
    bool m_Inside = false, m_InsideKnown = false;
    uint32_t m_InsideOf = 0;
    std::shared_ptr<Paragraph> m_Measure;
    SkSize m_Natural  = SkSize::MakeEmpty();
    float m_NaturalRatio = 0;
    bool m_HasNatural = false;
    /* The text of the box is another, or the box is : placeText() */
    bool m_TextMoved = false;
    void placeText(float width, float height);
    /* |m_Context| when the canvas is a box : the other contexts are owned by their JS object */
    const BoxStyle *boxStyle() const;
    std::unique_ptr<BoxContext> m_Box;
    /* See wearBox() */
    std::shared_ptr<const BoxStyle> m_Worn;
    bool m_InBox = false;
    /* Null without any */
    std::unique_ptr<BoxCorners> m_Corners;
    std::shared_ptr<const MathLengths> m_Lengths;
    std::shared_ptr<BackgroundEffect> m_BackgroundEffect;
    BackgroundEffect::Backdrop m_Backdrop;
    DisplayTree *m_DisplayTree = nullptr;
    DisplayNode *m_DisplayNode = nullptr;
    /* Its properties that are animated, most have none (Graphics/Animation.h) */
    AnimatedTrack *m_AnimatedTracks = nullptr;
    /* Null for most, see setKept() */
    Kept *m_Kept = nullptr;
    /* Most of what the last walk found in it is kept : it isn't put in a texture of its own when it moves */
    bool m_MostlyKept = false;
    class DrawnKept;
    /* What it has gets the size the layout gave, without a walk */
    void takeLayout();
    /* From the window, in points, whatever clips it. False when it's not displayed */
    bool distanceToWindow(float *distance);
    /* The places the window is dragged from, and what is under its buttons */
    void tellWindow(const LayerizeContext &layerContext);
    /* Its transform at the last walk (TransformScope::id), and how many canvases were drawn in it, and its opacity */
    uint64_t m_ScopeId    = 0;
    size_t m_ScopeContent = 0;
    float m_LastOpacity   = 1;
    /* false : the 2D context records what is drawn, see SkiaContext::CreateRecording() */
    bool m_OwnSurface = true;


    /* Reference to the Yoga node */
    YGNodeRef m_YogaRef;
};


} // namespace Graphics
} // namespace Nidium

#endif
