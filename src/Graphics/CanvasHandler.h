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
#include "Graphics/Geometry.h"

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
namespace Graphics {

class CanvasHandler;
class Paragraph;
class SkiaContext;
class CanvasContext;
class BoxContext;
class DisplayNode;
class DisplayTree;
struct BoxStyle;

struct ComposeContext
{
    CanvasHandler *handler;
    float left;
    float top;
    double opacity;
    double zoom;
    bool   needClip;
    Rect   clip;
};

struct LayerizeContext
{
    CanvasHandler *m_Layer;
    float m_pLeft;
    float m_pTop;
    double m_aOpacity;
    double m_aZoom;
    Rect *m_Clip;
    /* A press here drags the window : what the closest parent that says so says */
    bool m_Drag;

    void reset()
    {
        m_Layer      = NULL;
        m_pLeft      = 0.;
        m_pTop       = 0.;
        m_aOpacity   = 1.0;
        m_aZoom      = 1.0;
        m_Clip       = NULL;
        m_Drag       = false;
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
    CANVAS_DEF_CLASS_PROPERTY(EventReceiver,bool, true, State::kDefault);
    CANVAS_DEF_CLASS_PROPERTY(Display,      bool, true, State::kDefault);
    CANVAS_DEF_CLASS_PROPERTY(Opacity,      float, 1.0, State::kDefault);
    CANVAS_DEF_CLASS_CARDINAL_PROPERTY(Margin,   float, NAN, State::kDefault);
    CANVAS_DEF_CLASS_CARDINAL_PROPERTY(Padding,  float, NAN, State::kDefault);

    virtual CanvasHandlerBase *getParentBase()=0;
};


// {{{ CanvasHandler
class CanvasHandler : public CanvasHandlerBase, public Core::Events
{
public:
    friend class SkiaContext;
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
        TOUCH_EVENT,
        DRAG_EVENT,
        SCROLL_EVENT,
        PAINT_EVENT,
        MOUNT_EVENT,
        UNMOUNT_EVENT,
        CONTEXTLOST_EVENT,
        /* WEBGL_lose_context : the events of WebGL, see WebGLContext::loseContext() */
        WEBGLCONTEXTLOST_EVENT,
        WEBGLCONTEXTRESTORED_EVENT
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
    v8::Isolate *m_JsCx;

    struct
    {
        int width;
        int height;
        /* On a pixel of the display, which isn't always a whole point */
        double scrollTop;
        double scrollLeft;
        int _width, _height;
    } m_Content;

    struct
    {
        int x, y, xrel, yrel;
        bool consumed;
    } m_MousePosition;

    CanvasContext *getContext() const
    {
        return m_Context;
    }

    double getZoom() const
    {
        return m_Zoom;
    }

    inline float getPropLeftAbsolute()
    {
        return p_Left.getCachedValue();
    }

    inline float getPropTopAbsolute()
    {
        return p_Top.getCachedValue();
    }

    float getTopScrolled()
    {
        float top = getPropTop();
        if (m_CoordPosition == COORD_RELATIVE && m_Parent != NULL) {
            top -= m_Parent->m_Content.scrollTop;
        }

        return top;
    }

    float getLeftScrolled()
    {
        float left = getPropLeft();
        if (m_CoordPosition == COORD_RELATIVE && m_Parent != NULL) {
            left -= m_Parent->m_Content.scrollLeft;
        }
        return left;
    }

    /*
        Get the real dimensions computed by Yoga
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

        if (aleft) {
            *aleft = p_Left.getCachedValue();
        }

        if (atop) {
            *atop = p_Top.getCachedValue();
        }

        *width = ceilf(*width);
        *height = ceilf(*height);

        *left = floorf(*left);
        *top = floorf(*top);

        return true;
    }

    inline float getComputedTop() const {
        return YGNodeLayoutGetTop(m_YogaRef);
    }

    inline float getComputedLeft() const {
        return YGNodeLayoutGetLeft(m_YogaRef);
    }

    inline float getComputedRight() const {
        return YGNodeLayoutGetRight(m_YogaRef);
    }

    inline float getComputedBottom() const {
        return YGNodeLayoutGetBottom(m_YogaRef);
    }

    inline float getComputedWidth() const {
        return YGNodeLayoutGetWidth(m_YogaRef);
    }

    inline float getComputedHeight() const {
        return YGNodeLayoutGetHeight(m_YogaRef);
    }

    inline float getComputedAbsoluteLeft() const {
        return p_Left.getCachedValue();
    }

    inline float getComputedAbsoluteTop() const {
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

        YGNodeStyleSetDisplay(m_YogaRef, state ? YGDisplayFlex : YGDisplayNone);
    }

    void setOverflow(bool state) {
        m_Overflow = state;
        /* TODO: We should set YGOverflowScroll only if the view is scrollable */
        YGNodeStyleSetOverflow(m_YogaRef, state ? YGOverflowScroll : YGOverflowHidden);
    }

    /* What is out of the canvas isn't drawn : unlike setOverflow(), the style given to Yoga is left as it is */
    void setClipsContent(bool clips) {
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

    Paragraph *getMeasure() const {
        return m_Measure.get();
    }

    void setPropCoating(float value) override;

    void setScale(double x, double y);

    void setId(const char *str);

    double getScaleX() const
    {
        return m_ScaleX;
    }

    double getScaleY() const
    {
        return m_ScaleY;
    }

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


    void unrootHierarchy();

    void setContext(CanvasContext *context);
    /* The canvas has no context anymore, and the context no canvas */
    void detachContext();

    /*
        The canvas is a box of CSS : it paints |style| and |text| (one of
        them can be null, both : it isn't a box anymore) without a script,
        and has no "paint" event. The text is inside its paddings and its
        borders. False for a canvas that has another context.
    */
    bool setBox(std::shared_ptr<const BoxStyle> style, std::shared_ptr<Paragraph> text);

    /*
        What is drawn behind the canvas, whatever its context is (none included) : the window under it
        blurred, a shader... Null : nothing but what its box has (BoxStyle::effect)
    */
    void setBackgroundEffect(std::shared_ptr<BackgroundEffect> effect);
    /* The one that is drawn */
    const BackgroundEffect *getBackgroundEffect() const;
    /* The corners it has, in points, for the size of the canvas */
    double getBackgroundRadius() const;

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

    void setSize(float width, float height, bool redraw = true);
    void setPositioning(CanvasHandler::COORD_POSITION mode);
    void setScrollTop(double value);
    void setScrollLeft(double value);
    void computeAbsolutePosition();
    bool isOutOfBound();
    Rect getViewport();
    Rect getVisibleRect();

    bool bringToFront();
    bool sendToBack();
    void addChild(CanvasHandler *insert,
                  CanvasHandler::Position position = POSITION_FRONT);

    void insertBefore(CanvasHandler *insert, CanvasHandler *ref);
    void insertAfter(CanvasHandler *insert, CanvasHandler *ref);

    int getContentWidth();
    int getContentHeight();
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

    bool isDisplayed() const;
    bool isHidden() const;
    bool hasAFixedAncestor() const;
    void setPropOpacity(float val) override;
    void setZoom(double val);
    void removeFromParent(bool willBeAdopted = false);
    void getChildren(CanvasHandler **out) const;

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

    int m_SurfaceWidth  = 0;
    int m_SurfaceHeight = 0;

    void setCursor(int cursor);
    int getCursor();

    /*
        The configuration of Yoga for the boxes of CSS (setLayout()) : the
        layout of the specification, without what the other canvases keep
        of the old Yoga
    */
    static YGConfigRef StandardLayoutConfig();

    /* The layout of a box of CSS, copied from a node that has it. |clips| : what is out of the canvas isn't drawn */
    void setLayoutFrom(YGNodeConstRef from, bool clips);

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

    void invalidate()
    {
        m_NeedPaint = true;
    }

    CanvasHandler *getParent() const
    {
        return m_Parent;
    }

    CanvasHandlerBase *getParentBase() override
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
    int32_t countChildren() const;
    bool containsPoint(float x, float y);
    void layerize(LayerizeContext &layerContext,
        std::vector<ComposeContext> &compList, bool draw, uint64_t frame);

    CanvasHandler *m_Parent;
    CanvasHandler *m_Children;

    CanvasHandler *m_Next;
    CanvasHandler *m_Prev;
    CanvasHandler *m_Last;

    bool _handleEvent(Frontend::InputEvent *ev);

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

    void onTouch(Frontend::InputEvent *ev, Core::Args &args, CanvasHandler *handler);
    void onInputEvent(Frontend::InputEvent *ev);
    void onDrag(Frontend::InputEvent *ev, CanvasHandler *target, bool end = false);
    void onDrop(Frontend::InputEvent *ev, CanvasHandler *droped);

    void checkDrag(Frontend::InputEvent *ev,
                   Graphics::CanvasHandler *drag);
    void checkDrop(Frontend::InputEvent *ev,
                   Graphics::CanvasHandler *drag);

    int32_t m_nChildren;
    void dispatchMouseEvents(LayerizeContext &layerContext);
    COORD_POSITION m_CoordPosition;
    Visibility m_Visibility;

    double m_Zoom;

    double m_ScaleX, m_ScaleY;
    bool m_AllowNegativeScroll;
    /* What a scroll left that is less than a pixel of the display, added to the next one */
    double m_ScrollRestX = 0, m_ScrollRestY = 0;

    Frontend::Context *m_NidiumContext;
    WindowDrag m_WindowDrag = kWindowDrag_Inherit;

    struct
    {
        uint64_t idx;
        char *str;
    } m_Identifier;

    void recursiveScale(double x, double y, double oldX, double oldY);


    bool m_Overflow;
    bool m_ScrollableX = false;
    bool m_ScrollableY = false;
    /*
        A box of CSS (laid out with setLayout()) : what it scrolls ends
        after its padding and its border, as its content starts after them
    */
    bool m_ContentHasEdges = false;
    bool m_Loaded;
    int m_Cursor;
    bool m_NeedPaint = true;
    std::shared_ptr<Paragraph> m_Measure;
    /* |m_Context| when the canvas is a box : the other contexts are owned by their JS object */
    std::unique_ptr<BoxContext> m_Box;
    std::shared_ptr<BackgroundEffect> m_BackgroundEffect;
    BackgroundEffect::Backdrop m_Backdrop;
    DisplayTree *m_DisplayTree = nullptr;
    DisplayNode *m_DisplayNode = nullptr;
    /* false : the 2D context records what is drawn, see SkiaContext::CreateRecording() */
    bool m_OwnSurface = true;


    /* Reference to the Yoga node */
    YGNodeRef m_YogaRef;
};


} // namespace Graphics
} // namespace Nidium

#endif
