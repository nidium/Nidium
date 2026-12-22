/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <cmath>
#include "Graphics/CanvasHandler.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#include "Binding/JSApi.h"

#include "Interface/SystemInterface.h"
#include "Binding/JSCanvas2DContext.h"
#include "Graphics/BoxContext.h"
#include "Graphics/DisplayTree.h"
#include "Graphics/Paragraph.h"

using Nidium::Core::Args;
using Nidium::Frontend::Context;
using Nidium::Frontend::InputEvent;
using Nidium::Frontend::InputTouch;
using Nidium::Frontend::InputHandler;
using Nidium::Graphics::CanvasHandler;
using Nidium::Binding::Canvas2DContext;
using Nidium::Interface::UIInterface;

namespace Nidium {
namespace Graphics {

CanvasHandler::CanvasHandler(float width,
                             float height,
                             Context *nctx,
                             bool lazyLoad)
    : m_Context(NULL), m_JsCx(nctx->getNJS()->getJSContext()),
      m_Overflow(true), m_Parent(NULL), m_Children(NULL), m_Next(NULL),
      m_Prev(NULL), m_Last(NULL), m_Flags(0), m_nChildren(0),
      m_CoordPosition(COORD_DEFAULT), m_Visibility(CANVAS_VISIBILITY_VISIBLE),
      m_Zoom(1.0), m_ScaleX(1.0), m_ScaleY(1.0),
      m_AllowNegativeScroll(false), m_NidiumContext(nctx),
      m_Loaded(!lazyLoad), m_Cursor(UIInterface::ARROW)
{
    m_Identifier.idx = ++nctx->m_CanvasCreatedIdx;
    m_NidiumContext->m_CanvasListIdx.insert({m_Identifier.idx, this});
    m_Identifier.str = nullptr;

    if (!isnan(width)) {
        p_Width = nidium_max(width, 0);
        p_Width.setCachedValue(p_Width);
    }

    if (!isnan(height)) {
        p_Height = nidium_max(height, 0);
        p_Height.setCachedValue(p_Height);
    }

    m_YogaRef = YGNodeNewWithConfig(nctx->m_YogaConfig);

    YGNodeSetContext(m_YogaRef, this);

    YGNodeStyleSetPositionType(m_YogaRef, YGPositionTypeRelative);
    //YGNodeStyleSetPosition(m_YogaRef, YGEdgeLeft, p_Left);
    //YGNodeStyleSetPosition(m_YogaRef, YGEdgeTop, p_Top);


    if (p_Width >= 0) {
        YGNodeStyleSetWidth(m_YogaRef, p_Width);
    }

    if (p_Height >= 0) {
        YGNodeStyleSetHeight(m_YogaRef, p_Height);
    }

    YGNodeStyleSetOverflow(m_YogaRef, YGOverflowScroll);
    YGNodeStyleSetMinWidth(m_YogaRef, p_MinWidth);
    YGNodeStyleSetMinHeight(m_YogaRef, p_MinHeight);

    memset(&m_MousePosition, 0, sizeof(m_MousePosition));

    m_MousePosition.consumed = true;
    /* NaN when the size is left to the layout : not a valid int */
    float contentWidth  = p_Width;
    float contentHeight = p_Height;

    m_Content.width  = isnan(contentWidth) ? 0 : static_cast<int>(contentWidth);
    m_Content.height = isnan(contentHeight) ? 0 : static_cast<int>(contentHeight);

    m_Content._width  = m_Content.width;
    m_Content._height = m_Content.height;

    m_Content.scrollLeft = 0;
    m_Content.scrollTop  = 0;
}

/* What Yoga calls for a canvas measured by its text */
static YGSize MeasureParagraph(YGNodeConstRef node, float width, YGMeasureMode widthMode,
                               float height, YGMeasureMode heightMode)
{
    CanvasHandler *handler = static_cast<CanvasHandler *>(YGNodeGetContext(node));
    Paragraph *paragraph   = handler ? handler->getMeasure() : nullptr;

    if (!paragraph) {
        return { 0, 0 };
    }

    Paragraph::Fit fit = widthMode == YGMeasureModeExactly ? Paragraph::Fit::kExactly
                         : widthMode == YGMeasureModeAtMost ? Paragraph::Fit::kAtMost
                         : Paragraph::Fit::kUnbounded;

    /*
        Yoga applies a maximal width to the size it is given, but doesn't
        ask again for the height of the text at that width when nothing else
        bounds it (an absolute canvas)
    */
    const YGValue maxWidth = YGNodeStyleGetMaxWidth(node);

    if (maxWidth.unit == YGUnitPoint && fit != Paragraph::Fit::kExactly
        && (fit == Paragraph::Fit::kUnbounded || maxWidth.value < width)) {
        width = maxWidth.value;
        fit   = Paragraph::Fit::kAtMost;
    }

    const SkSize size = paragraph->measure(width, fit);

    return { size.width(), size.height() };
}

/* The baseline of its first line, for what is aligned on baselines */
static float BaselineOfParagraph(YGNodeConstRef node, float width, float height)
{
    CanvasHandler *handler = static_cast<CanvasHandler *>(YGNodeGetContext(node));
    Paragraph *paragraph   = handler ? handler->getMeasure() : nullptr;
    skia::textlayout::Paragraph *text = paragraph ? paragraph->get() : nullptr;

    return text ? text->getAlphabeticBaseline() : height;
}

void CanvasHandler::setMeasure(std::shared_ptr<Paragraph> paragraph)
{
    if (paragraph && m_nChildren != 0) {
        /* Yoga only measures leaves */
        return;
    }

    m_Measure = std::move(paragraph);

    if (m_Measure) {
        YGNodeSetMeasureFunc(m_YogaRef, MeasureParagraph);
        YGNodeSetBaselineFunc(m_YogaRef, BaselineOfParagraph);
        /* The sizes it is given are rounded up : a narrower box would break its last word */
        YGNodeSetNodeType(m_YogaRef, YGNodeTypeText);
        /* Its text changed : the sizes Yoga remembers are the ones of the old one */
        YGNodeMarkDirty(m_YogaRef);
    } else if (YGNodeHasMeasureFunc(m_YogaRef)) {
        YGNodeMarkDirty(m_YogaRef);
        YGNodeSetMeasureFunc(m_YogaRef, nullptr);
        YGNodeSetBaselineFunc(m_YogaRef, nullptr);
        YGNodeSetNodeType(m_YogaRef, YGNodeTypeDefault);
    }
}

YGConfigRef CanvasHandler::StandardLayoutConfig()
{
    static YGConfigRef standard = nullptr;

    if (standard == nullptr) {
        standard = YGConfigNew();
        YGConfigSetPointScaleFactor(standard,
            Interface::SystemInterface::GetInstance()->backingStorePixelRatio());
    }

    return standard;
}

void CanvasHandler::setLayoutFrom(YGNodeConstRef from, bool clips)
{
    if (YGNodeGetConfig(m_YogaRef) != StandardLayoutConfig()) {
        YGNodeSetConfig(m_YogaRef, StandardLayoutConfig());
    }

    YGNodeCopyStyle(m_YogaRef, from);
    this->setFixedInParent(false);
    this->setClipsContent(clips);

    if (!m_ContentHasEdges) {
        m_ContentHasEdges = true;
        this->spilled();
    }
}

void CanvasHandler::computeLayoutPositions()
{
    YGNodeCalculateLayout(m_YogaRef, p_Width, p_Height, YGDirectionLTR);
}

void CanvasHandler::setPositioning(CanvasHandler::COORD_POSITION mode)
{
    if (mode != m_CoordPosition) {
        this->spilled();
    }

    m_CoordPosition = mode;
    switch (mode) {
        case CanvasHandler::COORD_DEFAULT:
        case CanvasHandler::COORD_FIXED:
            /* Relative in Yoga means that it interacts with the flexbox */
            YGNodeStyleSetPositionType(m_YogaRef, YGPositionTypeRelative);
            break;
        case CanvasHandler::COORD_RELATIVE:
        case CanvasHandler::COORD_ABSOLUTE:
            YGNodeStyleSetPositionType(m_YogaRef, YGPositionTypeAbsolute);
            break;
    }

    this->computeAbsolutePosition();
}

void CanvasHandler::setId(const char *str)
{
    if (!str) {
        return;
    }

    if (m_Identifier.str) {
        m_NidiumContext->m_CanvasList.erase(m_Identifier.str);
    }

    m_NidiumContext->m_CanvasList.set(str, this);

    if (m_Identifier.str) {
        free(m_Identifier.str);
    }

    m_Identifier.str = strdup(str);
}

void CanvasHandler::setPropMinWidth(float width)
{
    p_MinWidth.set(width);

    if (p_MinWidth.isPercentageValue()) {
        YGNodeStyleSetMinWidthPercent(m_YogaRef, p_MinWidth);

        return;
    }

    YGNodeStyleSetMinWidth(m_YogaRef, p_MinWidth);
}

void CanvasHandler::setPropMinHeight(float height)
{
    p_MinHeight.set(height);

    if (p_MinHeight.isPercentageValue()) {
        YGNodeStyleSetMinHeightPercent(m_YogaRef, p_MinHeight);

        return;
    }

    YGNodeStyleSetMinHeight(m_YogaRef, p_MinHeight);
}

void CanvasHandler::setPropMaxWidth(float width)
{
    p_MaxWidth.set(width);

    if (p_MaxWidth.isPercentageValue()) {
        YGNodeStyleSetMaxWidthPercent(m_YogaRef, p_MaxWidth);

        return;
    }

    YGNodeStyleSetMaxWidth(m_YogaRef, p_MaxWidth);
}

void CanvasHandler::setPropMaxHeight(float height)
{
    p_MaxHeight.set(height);

    if (p_MaxHeight.isPercentageValue()) {
        YGNodeStyleSetMaxHeightPercent(m_YogaRef, p_MaxHeight);

        return;
    }

    YGNodeStyleSetMaxHeight(m_YogaRef, p_MaxHeight);
}

void CanvasHandler::setPropWidth(float width)
{
    if (p_Width.get() == width) {
        return;
    }

    p_Width.set(width);

    if (isnan(width)) {
        YGNodeStyleSetWidthAuto(m_YogaRef);
        return;
    }

    if (p_Width.isPercentageValue()) {
        YGNodeStyleSetWidthPercent(m_YogaRef, width >= 0 && !isnan(width) ? width : YGUndefined);
    } else {
        YGNodeStyleSetWidth(m_YogaRef, width >= 0 && !isnan(width) ? width : YGUndefined);
    }
}

void CanvasHandler::setPropHeight(float height)
{
    if (p_Height.get() == height) {
        return;
    }

    p_Height.set(height);

    if (isnan(height)) {
        YGNodeStyleSetHeightAuto(m_YogaRef);
        return;
    }

    if (p_Height.isPercentageValue()) {
        YGNodeStyleSetHeightPercent(m_YogaRef, height >= 0 && !isnan(height) ? height : YGUndefined);
    } else {
        YGNodeStyleSetHeight(m_YogaRef, height >= 0 && !isnan(height) ? height : YGUndefined);
    }
}

void CanvasHandler::setSize(float width, float height, bool redraw)
{
    setPropWidth(width);
    setPropHeight(height);
}

bool CanvasHandler::setSurfaceSize(int width, int height)
{
    width  = nidium_max(width, 1);
    height = nidium_max(height, 1);

    if (m_Context && !this->hasSurfaceSize()) {
        /* What it drew has the units of the display */
        return false;
    }

    if (width == m_SurfaceWidth && height == m_SurfaceHeight) {
        return true;
    }

    m_SurfaceWidth  = width;
    m_SurfaceHeight = height;

    if (m_Context) {
        m_Context->setSize(width, height);
        this->invalidate();
    }

    return true;
}

float CanvasHandler::getPixelRatio() const
{
    return this->hasSurfaceSize()
               ? 1.f
               : Interface::SystemInterface::GetInstance()->backingStorePixelRatio();
}

void CanvasHandler::deviceSetSize(float width, float height)
{
    /* A surface with its own size doesn't follow the layout */
    if (m_Context && !this->hasSurfaceSize()) {
        m_Context->setSize(width + (p_Coating * 2),
                           height + (p_Coating * 2));

        m_NidiumContext->statsIncResize();
    }

    Args arg;

    arg[0].set(width);
    arg[1].set(height);

    this->fireEventSync<CanvasHandler>(RESIZE_EVENT, arg);
}


void CanvasHandler::setPropCoating(float coating)
{
    if (coating == p_Coating) {
        return;
    }

    int tmppadding = p_Coating;

    p_Coating = nidium_max(coating, 0);
    this->spilled();

    if (m_Context && !this->hasSurfaceSize()) {
        /* The size the layout gave : a canvas whose style has no size has no other */
        float width  = p_Width.getCachedValue();
        float height = p_Height.getCachedValue();

        m_Context->translate(-tmppadding, -tmppadding);

        if (!std::isnan(width) && !std::isnan(height)) {
            m_Context->setSize(width + (p_Coating * 2),
                               height + (p_Coating * 2));
        }

        m_Context->translate(p_Coating, p_Coating);

        this->invalidate();
    }
}

/*
    A position is kept on a pixel of the display (half a point on a display
    with a ratio of 2): what is drawn stays sharp. What is left is kept for
    the next time, so that slow scrolling adds up.
*/
static double SnapScroll(double value, double *rest)
{
    double ratio   = Interface::SystemInterface::GetInstance()->backingStorePixelRatio();
    double snapped = round((value + *rest) * ratio) / ratio;

    *rest = value + *rest - snapped;

    return snapped;
}

void CanvasHandler::setScrollLeft(double value)
{
    if (value < 0 && !m_AllowNegativeScroll) value = 0;

    /* What a canvas that doesn't clip has goes out of it */
    if (m_Overflow && value != m_Content.scrollLeft) {
        this->spilled();
    }

    m_Content.scrollLeft = value;
}

void CanvasHandler::setScrollTop(double value)
{
    if (value < 0 && !m_AllowNegativeScroll) value = 0;

    if (m_Overflow && value != m_Content.scrollTop) {
        this->spilled();
    }

    m_Content.scrollTop = value;
}

/*
    False when it's already there : taking a canvas out and putting it back loses its layout until the
    next one is computed (it's drawn nowhere meanwhile)
*/
bool CanvasHandler::bringToFront()
{
    if (!m_Parent || !m_Next) {
        return false;
    }

    m_Parent->addChild(this, POSITION_FRONT);

    return true;
}

bool CanvasHandler::sendToBack()
{
    if (!m_Parent || !m_Prev) {
        return false;
    }

    m_Parent->addChild(this, POSITION_BACK);

    return true;
}

void CanvasHandler::insertBefore(CanvasHandler *insert, CanvasHandler *ref)
{
    if (!ref || !insert) {
        this->addChild(insert, POSITION_FRONT);
        return;
    }
    if (ref->getParent() != this || ref == insert || insert == this) {
        return;
    }

    insert->removeFromParent(true);

    insert->m_Prev = ref->m_Prev;
    insert->m_Next = ref;

    if (ref->m_Prev) {
        ref->m_Prev->m_Next = insert;
    } else {
        m_Children = insert;
    }
    ref->m_Prev = insert;

    /* At the same place for Yoga : it was added at the end, and laid out after its next siblings */
    uint32_t index = 0;

    for (CanvasHandler *cur = insert->m_Prev; cur != NULL; cur = cur->m_Prev) {
        index++;
    }

    YGNodeInsertChild(m_YogaRef, insert->m_YogaRef, index);

    insert->m_Parent = this;
    m_nChildren++;
    this->spilled();
    m_RowsFrom = nullptr;
}

void CanvasHandler::insertAfter(CanvasHandler *insert, CanvasHandler *ref)
{
    if (!ref) {
        this->addChild(insert, POSITION_FRONT);
        return;
    }

    this->insertBefore(insert, ref->m_Next);
}

void CanvasHandler::addChild(CanvasHandler *insert,
                             CanvasHandler::Position position)
{
    if (!insert || insert == this) {
        return;
    }
    /* Already belong to a parent? move it */
    insert->removeFromParent(true);

    switch (position) {
        case POSITION_FRONT:
            if (!m_Children) {
                m_Children = insert;
            }
            insert->m_Next = NULL;
            insert->m_Prev = m_Last;

            if (m_Last) {
                m_Last->m_Next = insert;
            }

            m_Last = insert;
            break;
        case POSITION_BACK:
            if (!m_Last) {
                m_Last = insert;
            }
            if (m_Children) {
                m_Children->m_Prev = insert;
            }
            insert->m_Next = m_Children;
            insert->m_Prev = NULL;
            m_Children     = insert;
            break;
    }

    /* The first child of Yoga too, when it's the first canvas */
    YGNodeInsertChild(m_YogaRef, insert->m_YogaRef, position == POSITION_BACK ? 0 : m_nChildren);

    insert->m_Parent = this;
    m_nChildren++;
    this->spilled();
    m_RowsFrom = nullptr;

    Args arg;
    insert->fireEventSync<CanvasHandler>(MOUNT_EVENT, arg);

}

void CanvasHandler::removeFromParent(bool willBeAdopted)
{
    if (!m_Parent) {
        return;
    }

    InputHandler *inputHandler = m_NidiumContext->getInputHandler();
    if (!willBeAdopted && inputHandler->getCurrentClickedHandler() == this) {
        inputHandler->setCurrentClickedHandler(nullptr);
    }

    if (m_Parent->m_Children == this) {
        m_Parent->m_Children = m_Next;
    }

    if (m_Parent->m_Last == this) {
        m_Parent->m_Last = m_Prev;
    }

    if (m_Prev) {
        m_Prev->m_Next = m_Next;
    }
    if (m_Next) {
        m_Next->m_Prev = m_Prev;
    }

    m_Parent->m_nChildren--;
    m_Parent->spilled();
    m_Parent->m_RowsFrom = nullptr;

    YGNodeRemoveChild(m_Parent->m_YogaRef, m_YogaRef);

    m_Parent = NULL;
    m_Next   = NULL;
    m_Prev   = NULL;

    /*
    Args arg;
    this->fireEventSync<CanvasHandler>(UNMOUNT_EVENT, arg);
    */
}

/*
    dispatch all unprocessed mouse event to |this| canvas.
    This is called for every drawn canvas at every frame
*/
void CanvasHandler::dispatchMouseEvents(LayerizeContext &layerContext)
{
    if (!p_EventReceiver) {
        return;
    }

    std::vector<InputEvent> *eventList = m_NidiumContext->getInputHandler()->getEvents();

    if (eventList->size() == 0) {
        return;
    }

    Rect actualRect;
    actualRect.m_fLeft   = p_Left.getCachedValue();
    actualRect.m_fTop    = p_Top.getCachedValue();
    actualRect.m_fRight  = p_Width.getCachedValue() + actualRect.m_fLeft;
    actualRect.m_fBottom = p_Height.getCachedValue() + actualRect.m_fTop;

    if (layerContext.m_Clip) {

        if (!actualRect.intersect(layerContext.m_Clip->m_fLeft,
                                  layerContext.m_Clip->m_fTop,
                                  layerContext.m_Clip->m_fRight,
                                  layerContext.m_Clip->m_fBottom)) {

            return;
        }
    }

    /*
        |evlist| is the list of event regarding |this| canvas.
    */
    ape_pool_list_t *evlist = NULL;

    /*
        Loop through all new events
    */
    for (auto &ev : *eventList) {
        /* This event is happening in a zone inside |this| canvas  */
        if (ev.isInRect(actualRect)) {
            /*
                Increment depth (Nth canvas affected by this event)
            */
            ev.inc();

            if (!evlist) {
                evlist = ape_new_pool_list(0, 4);
            }

            /* 
               Dupplicate the event and set |this|
               as the handler of the new event 
            */
            InputEvent *dup = ev.dupWithHandler(this);

            ape_pool_push(evlist, dup);
        }
    }


    if (evlist) {
        /*
            m_NidiumContext->m_CanvasEventsCanvas is a set of all lists
        */
        ape_pool_push(&m_NidiumContext->m_CanvasEventsCanvas, evlist);
    }
}

void CanvasHandler::layerize(LayerizeContext &layerContext,
    std::vector<ComposeContext> &compList, bool draw, uint64_t frame)
{
    CanvasHandler *cur;
    Rect nclip;
    /* Dragging the window from here : said by this canvas, or by the closest parent that says */
    bool drag = m_WindowDrag == kWindowDrag_Inherit ? layerContext.m_Drag : m_WindowDrag == kWindowDrag_Yes;

    if (m_Visibility == CANVAS_VISIBILITY_HIDDEN || p_Opacity == 0.0) {
        return;
    }

    // double pzoom = this->zoom * azoom;
    double popacity = p_Opacity * layerContext.m_aOpacity;

    float tmpLeft, tmpTop;
    float nwidth, nheight;

    /* Read the values from Yoga */
    if (!getDimensions(&nwidth, &nheight, &tmpLeft, &tmpTop)) {
        nlog("Could get dimensions");
        /* Couldn't read one of the value */
        return;
    }

    /*
        Check if we need to resize the element.
        p_Width|Height alternative values hold the last computed Yoga value.

        This will trigger an onResize event on the element
    */
    if (nwidth != p_Width.getCachedValue()
        || nheight != p_Height.getCachedValue()) {

        p_Width.setCachedValue(nwidth);
        p_Height.setCachedValue(nheight);


        deviceSetSize(nwidth, nheight);
        m_NeedPaint = true;
    }

    int maxChildrenWidth  = p_Width.getCachedValue(),
        maxChildrenHeight = p_Height.getCachedValue();
    /* What follows the children of a box of CSS, in what it scrolls : its padding and its border */
    int edgeRight = 0, edgeBottom = 0;

    if (m_ContentHasEdges) {
        edgeRight  = lroundf(YGNodeLayoutGetPadding(m_YogaRef, YGEdgeRight) + YGNodeLayoutGetBorder(m_YogaRef, YGEdgeRight));
        edgeBottom = lroundf(YGNodeLayoutGetPadding(m_YogaRef, YGEdgeBottom) + YGNodeLayoutGetBorder(m_YogaRef, YGEdgeBottom));
    }


    /* Where its children are placed from, for the ones the walk doesn't go to (place()) */
    m_Placed             = m_NidiumContext->getPlacement();
    m_ChildrenLeft       = tmpLeft + layerContext.m_pLeft;
    m_ChildrenTop        = tmpTop + layerContext.m_pTop;
    m_ChildrenScrollLeft = -m_Content.scrollLeft;
    m_ChildrenScrollTop  = -m_Content.scrollTop;

    /*
        This is the base surface on top of the window frame buffer
    */
    if (layerContext.m_Layer == NULL && m_Context) {
        layerContext.m_Layer = this;
    } else {
        bool willDraw = true;
        double cleft = 0.0, ctop = 0.0;

        if (m_CoordPosition != COORD_ABSOLUTE) {
            cleft = layerContext.m_pLeft;
            ctop  = layerContext.m_pTop;
        }
        /*
            Set the absolute position
        */
        p_Left.setCachedValue(cleft + tmpLeft);
        p_Top.setCachedValue(ctop + tmpTop);

        /*
            draw current context on top of the root layer
        */
        /* How far around it something of it is drawn */
        const float reach = this->reach();

        willDraw = (!layerContext.m_Clip || m_CoordPosition == COORD_ABSOLUTE
                    || (layerContext.m_Clip->checkIntersect(
                      p_Left.getCachedValue() - reach, p_Top.getCachedValue() - reach,
                      p_Left.getCachedValue() + reach + YGNodeLayoutGetWidth(m_YogaRef),
                      p_Top.getCachedValue() + reach + YGNodeLayoutGetHeight(m_YogaRef))));

        if (willDraw && !m_Loaded) {
            m_Loaded = true;
            this->checkLoaded();
        }

        if (draw && willDraw) {

            ComposeContext compctx = {
                .handler  = this,
                .left     = p_Left.getCachedValue() - p_Coating,
                .top      = p_Top.getCachedValue() - p_Coating,
                .opacity  = popacity,
                .zoom     = m_Zoom,
                .needClip = (m_CoordPosition != COORD_ABSOLUTE && layerContext.m_Clip),
                .clip     = layerContext.m_Clip ? *layerContext.m_Clip : Rect()
            };

            if (m_Context) {
                m_Context->markFrame(frame);
            }

            /*
                A canvas has no context (and no surface) until something is
                drawn on it : it still gets the mouse events, and the paint
                event during which its context can be created.
            */
            if (m_NidiumContext->tracksDragRegions()) {
                Rect seen;

                seen.m_fLeft   = p_Left.getCachedValue();
                seen.m_fTop    = p_Top.getCachedValue();
                seen.m_fRight  = p_Width.getCachedValue() + seen.m_fLeft;
                seen.m_fBottom = p_Height.getCachedValue() + seen.m_fTop;

                /* What shows of it, as for the events of the mouse */
                if (!layerContext.m_Clip
                    || seen.intersect(layerContext.m_Clip->m_fLeft, layerContext.m_Clip->m_fTop,
                                      layerContext.m_Clip->m_fRight, layerContext.m_Clip->m_fBottom)) {
                    m_NidiumContext->addDragRegion(seen, drag);
                }
            }

            this->dispatchMouseEvents(layerContext);

            /* XXX: This could mutate the current state
               of the canvas since it enter the JS */

            if (m_NeedPaint) {
                m_NeedPaint = false;
                this->paint();
            }

            /*
                The JS callback could have removed
                the canvas from its parent
            */
            if (!m_Parent) {
                return;
            }

            /* Nothing to compose without a context, but what is drawn behind the canvas */
            if (m_Context || this->getBackgroundEffect()) {
                if (m_Context) {
                    m_Context->markFrame(frame);
                }

                compList.push_back(std::move(compctx));
            }
        }
    }

    if (!m_Overflow) {
        if (layerContext.m_Clip == NULL) {
            layerContext.m_Clip            = &nclip;
            layerContext.m_Clip->m_fLeft   = p_Left.getCachedValue();
            layerContext.m_Clip->m_fTop    = p_Top.getCachedValue();
            layerContext.m_Clip->m_fRight  = getComputedWidth() + p_Left.getCachedValue();
            layerContext.m_Clip->m_fBottom = getComputedHeight() + p_Top.getCachedValue();
            /*
                if clip is not null, reduce it to intersect the current rect.
                /!\ clip->intersect changes "clip"
            */

        } else if (!layerContext.m_Clip->intersect(
                       p_Left.getCachedValue(),
                       p_Top.getCachedValue(),
                       p_Width.getCachedValue() + p_Left.getCachedValue(),
                       p_Height.getCachedValue() + p_Top.getCachedValue())) {

            /* don't need to draw children (out of bounds) */
            return;
        }
    }

    /*
        Out of the clip, with all it has : the last walk that went through
        its children found how far out of its box something of them is
        drawn, and nothing changed since (the layout of Yoga is the one it
        saw, and what the layout doesn't tell calls spilled()). Most of a
        document that scrolls is such boxes, which cost nothing more than
        this. What it scrolls is as high and as wide as it was then, and the
        canvases it has keep the place they had, until it's asked (place()).
        A point more than what is drawn : what the canvases it has are
        rounded to (the pixels of the display) can have moved by one.
    */
    if (m_Overflow && m_InkKnown && layerContext.m_Clip
        && layerContext.m_Layer != this && m_CoordPosition != COORD_ABSOLUTE
        && !YGNodeGetHasNewLayout(m_YogaRef)
        && !layerContext.m_Clip->checkIntersect(
            p_Left.getCachedValue() - m_InkLeft - 1,
            p_Top.getCachedValue() - m_InkTop - 1,
            p_Left.getCachedValue() + YGNodeLayoutGetWidth(m_YogaRef)
                + m_InkRight + 1,
            p_Top.getCachedValue() + YGNodeLayoutGetHeight(m_YogaRef)
                + m_InkBottom + 1)) {
        return;
    }

    const bool sameRows = m_RowsFrom && m_InkKnown && layerContext.m_Clip && layerContext.m_Layer != this
                          && m_Zoom == 1.0 && !YGNodeGetHasNewLayout(m_YogaRef);

    YGNodeSetHasNewLayout(m_YogaRef, false);

    /* What this walk finds, when it gets to the end : first what the canvas draws itself */
    const float ownReach = this->reach();
    float ink[4]
        = { -ownReach, -ownReach, YGNodeLayoutGetWidth(m_YogaRef) + ownReach,
            YGNodeLayoutGetHeight(m_YogaRef) + ownReach };
    bool inkKnown = m_Zoom == 1.0;

    m_InkKnown = false;

    if (m_nChildren) {
        Rect tmpClip;

        /* Save the clip */
        if (layerContext.m_Clip != NULL) {
            memcpy(&tmpClip, layerContext.m_Clip, sizeof(Rect));
        }

        /* A listener of "paint" or of the mouse can have scrolled it */
        m_ChildrenScrollLeft = -m_Content.scrollLeft;
        m_ChildrenScrollTop  = -m_Content.scrollTop;
        cur = m_Children;

        /* (in what scrolls its children, where they are shown from) */
        float rowsTo = 0;
        bool inRows  = sameRows && m_RowsFrom;

        if (inRows) {
            auto bottomOf = [](const CanvasHandler *row) {
                return YGNodeLayoutGetTop(row->m_YogaRef) + YGNodeLayoutGetHeight(row->m_YogaRef);
            };
            const float base = tmpTop + layerContext.m_pTop + m_ChildrenScrollTop;
            const float from = layerContext.m_Clip->m_fTop - base - m_RowsReach - 2;

            rowsTo = layerContext.m_Clip->m_fBottom - base + m_RowsReach + 2;
            cur    = m_RowsFrom;

            while (cur->m_Prev && bottomOf(cur->m_Prev) >= from) {
                cur = cur->m_Prev;
            }

            while (cur->m_Next && cur->m_Next != m_RowsEnd && bottomOf(cur) < from) {
                cur = cur->m_Next;
            }

            m_RowsFrom = cur;
            /* The others are as they were */
            maxChildrenWidth  = nidium_max(maxChildrenWidth, m_Content._width);
            maxChildrenHeight = nidium_max(maxChildrenHeight, m_Content._height);
            ink[0]            = -m_InkLeft;
            ink[1]            = -m_InkTop;
            ink[2]            = YGNodeLayoutGetWidth(m_YogaRef) + m_InkRight;
            ink[3]            = YGNodeLayoutGetHeight(m_YogaRef) + m_InkBottom;
        }

        /* Occlusion culling */
        for (; cur != NULL; cur = cur->m_Next) {
            if (inRows) {
                if (cur != m_RowsEnd && YGNodeLayoutGetTop(cur->m_YogaRef) > rowsTo) {
                    cur = m_RowsEnd;
                }

                inRows = cur != m_RowsEnd;

                if (!cur) {
                    break;
                }
            }

            int offsetLeft = 0, offsetTop = 0;
            if (cur->m_CoordPosition != COORD_FIXED) {
                offsetLeft = m_ChildrenScrollLeft;
                offsetTop  = m_ChildrenScrollTop;
            }

            struct LayerizeContext ctx
                = {.m_Layer      = layerContext.m_Layer,
                   .m_pLeft      = tmpLeft + layerContext.m_pLeft + offsetLeft,
                   .m_pTop       = tmpTop  + layerContext.m_pTop  + offsetTop,
                   .m_aOpacity   = popacity,
                   .m_aZoom      = m_Zoom,
                   .m_Clip       = layerContext.m_Clip,
                   .m_Drag       = drag};

            cur->layerize(ctx, compList, draw, frame);

            if (inkKnown && !cur->addInk(offsetLeft, offsetTop, ink)) {
                inkKnown = false;
            }

            /*
                Incrementaly check the bottom/right most children
                in order to compute the contentHeight/Width
            */
            if (cur->m_CoordPosition != COORD_ABSOLUTE
                && cur->m_CoordPosition != COORD_FIXED
                && cur->m_Visibility == CANVAS_VISIBILITY_VISIBLE) {

                int actualChildrenHeightPlusTop
                    = cur->getComputedTop() + (cur->m_Overflow
                                                       ? cur->m_Content._height
                                                       : cur->getComputedHeight());
                int actualChildrenWidthPlusLeft
                    = cur->getComputedLeft() + (cur->m_Overflow
                                                        ? cur->m_Content._width
                                                        : cur->getComputedWidth());

                if (actualChildrenHeightPlusTop + edgeBottom > maxChildrenHeight) {
                    maxChildrenHeight = actualChildrenHeightPlusTop + edgeBottom;
                }
                if (actualChildrenWidthPlusLeft + edgeRight > maxChildrenWidth) {
                    maxChildrenWidth = actualChildrenWidthPlusLeft + edgeRight;
                }
            }
            /* restore the old clip (layerize could have altered it) */
            if (layerContext.m_Clip != NULL) {
                memcpy(layerContext.m_Clip, &tmpClip, sizeof(Rect));
            }
        }
    }
    if (!sameRows) {
        this->findRows();
    }

    m_InkKnown  = inkKnown;
    m_InkLeft   = -ink[0];
    m_InkTop    = -ink[1];
    m_InkRight  = ink[2] - YGNodeLayoutGetWidth(m_YogaRef);
    m_InkBottom = ink[3] - YGNodeLayoutGetHeight(m_YogaRef);

    if (m_Content._height != maxChildrenHeight) {
        m_Content._height = maxChildrenHeight;

        this->propertyChanged(kContentHeight_Changed);
    }
    if (m_Content._width != maxChildrenWidth) {
        m_Content._width = maxChildrenWidth;

        this->propertyChanged(kContentWidth_Changed);
    }

    if (layerContext.m_Layer == this) {
        m_MousePosition.consumed = true;
        m_MousePosition.xrel     = 0;
        m_MousePosition.yrel     = 0;
    }
}

// {{{ Getters
int CanvasHandler::getContentWidth() const
{
    return m_Content._width;
}

int CanvasHandler::getContentHeight() const
{
    return m_Content._height;
}

/* TODO: optimize tail recursion? */
bool CanvasHandler::hasAFixedAncestor() const
{
    if (m_CoordPosition == COORD_FIXED) {
        return true;
    }
    return (m_Parent ? m_Parent->hasAFixedAncestor() : false);
}

/* Compute whether or the canvas is going to be drawn */
bool CanvasHandler::isDisplayed() const
{
    if (m_Visibility == CANVAS_VISIBILITY_HIDDEN) {
        return false;
    }

    return (m_Parent ? m_Parent->isDisplayed() : true);
}

void CanvasHandler::place()
{
    const uint64_t placement = m_NidiumContext->getPlacement();

    /* The canvas of the window is where the walk left it */
    if (m_Placed == placement || !m_Parent) {
        return;
    }

    m_Parent->place();

    float left = YGNodeLayoutGetLeft(m_YogaRef),
          top  = YGNodeLayoutGetTop(m_YogaRef);

    if (isnan(left) || isnan(top)) {
        /* Not laid out yet */
        return;
    }

    /* As layerize() does */
    left = floorf(left);
    top  = floorf(top);

    float fromLeft = m_Parent->m_ChildrenLeft,
          fromTop  = m_Parent->m_ChildrenTop;

    if (m_CoordPosition != COORD_FIXED) {
        fromLeft += m_Parent->m_ChildrenScrollLeft;
        fromTop += m_Parent->m_ChildrenScrollTop;
    }

    p_Left.setCachedValue((m_CoordPosition != COORD_ABSOLUTE ? fromLeft : 0)
                          + left);
    p_Top.setCachedValue((m_CoordPosition != COORD_ABSOLUTE ? fromTop : 0)
                         + top);

    m_Placed             = placement;
    m_ChildrenLeft       = left + fromLeft;
    m_ChildrenTop        = top + fromTop;
    m_ChildrenScrollLeft = -m_Content.scrollLeft;
    m_ChildrenScrollTop  = -m_Content.scrollTop;
}

void CanvasHandler::spilled()
{
    /*
        All of them : one that is hidden was left as it was by the walk,
        which says nothing of the ones above it
    */
    for (CanvasHandler *cur = this; cur != NULL; cur = cur->m_Parent) {
        cur->m_InkKnown = false;
    }
}

float CanvasHandler::reach() const
{
    const BackgroundEffect *effect = this->getBackgroundEffect();

    return effect ? nidium_max(static_cast<float>(p_Coating),
                               static_cast<float>(effect->spread()))
                  : p_Coating;
}

void CanvasHandler::findRows()
{
    /* Fewer cost nothing to look at */
    static constexpr int kMany = 32;

    m_RowsFrom = m_RowsEnd = nullptr;
    m_RowsReach            = 0;

    if (m_nChildren < kMany) {
        return;
    }

    float top = -INFINITY, bottom = -INFINITY;
    int count          = 0;
    CanvasHandler *cur = m_Children;

    for (; cur; cur = cur->m_Next, count++) {
        const float at = YGNodeLayoutGetTop(cur->m_YogaRef), to = at + YGNodeLayoutGetHeight(cur->m_YogaRef);

        if ((cur->m_CoordPosition != COORD_DEFAULT && cur->m_CoordPosition != COORD_RELATIVE) || !(at >= top)
            || !(to >= bottom)) {
            break;
        }

        top         = at;
        bottom      = to;
        m_RowsReach = nidium_max(m_RowsReach, cur->reach());

        if (cur->m_Overflow && cur->m_nChildren && cur->m_InkKnown) {
            m_RowsReach = nidium_max(m_RowsReach, nidium_max(cur->m_InkTop, cur->m_InkBottom));
        }
    }

    if (count >= kMany) {
        m_RowsFrom = m_Children;
        m_RowsEnd  = cur;
    }
}

bool CanvasHandler::addInk(float scrolledLeft,
                           float scrolledTop,
                           float ink[4]) const
{
    if (m_Visibility == CANVAS_VISIBILITY_HIDDEN || p_Opacity == 0.0) {
        /* Draws nothing : showing it calls spilled() */
        return true;
    }

    /* Placed in the window, and never clipped */
    if (m_CoordPosition == COORD_ABSOLUTE || m_Zoom != 1.0) {
        return false;
    }

    const float left   = YGNodeLayoutGetLeft(m_YogaRef),
                top    = YGNodeLayoutGetTop(m_YogaRef);
    const float width  = YGNodeLayoutGetWidth(m_YogaRef),
                height = YGNodeLayoutGetHeight(m_YogaRef);

    if (isnan(left) || isnan(top) || isnan(width) || isnan(height)) {
        return false;
    }

    float out[4];

    if (!m_Overflow || m_nChildren == 0) {
        /* What it has is clipped to its box : only what it draws around it */
        out[0] = out[1] = out[2] = out[3] = this->reach();
    } else if (m_InkKnown) {
        out[0] = m_InkLeft;
        out[1] = m_InkTop;
        out[2] = m_InkRight;
        out[3] = m_InkBottom;
    } else {
        return false;
    }

    ink[0] = nidium_min(ink[0], left + scrolledLeft - out[0]);
    ink[1] = nidium_min(ink[1], top + scrolledTop - out[1]);
    ink[2] = nidium_max(ink[2], left + scrolledLeft + width + out[2]);
    ink[3] = nidium_max(ink[3], top + scrolledTop + height + out[3]);

    return true;
}

void CanvasHandler::computeAbsolutePosition()
{
    if (m_CoordPosition == COORD_ABSOLUTE) {
        p_Top.setCachedValue(this->getPropTop());
        p_Left.setCachedValue(this->getPropLeft());
        return;
    }

    double ctop = this->getTopScrolled(), cleft = this->getLeftScrolled();

    CanvasHandler *cparent = m_Parent;

    while (cparent != NULL) {

        ctop += cparent->getTopScrolled();
        cleft += cparent->getLeftScrolled();

        if (cparent->m_CoordPosition == COORD_ABSOLUTE) {
            break;
        }

        cparent = cparent->getParent();
    }

    p_Top.setCachedValue(ctop);
    p_Left.setCachedValue(cleft);
}

void CanvasHandler::setWindowDrag(WindowDrag drag)
{
    if (m_WindowDrag == drag) {
        return;
    }

    m_WindowDrag = drag;

    /* The regions are worked out by the frames, from now on */
    m_NidiumContext->trackDragRegions();
    m_NidiumContext->requestFrame();
}

/*
    Where the last layout put it in the window, and its size : what was asked
    for a size can be a percentage, or nothing
*/
Rect CanvasHandler::getPlacedRect()
{
    const float left = this->getPropLeftAbsolute(),
                top  = this->getPropTopAbsolute(),
                width  = p_Width.getCachedValue(),
                height = p_Height.getCachedValue();

    Rect rect;

    /* NaN before the first layout */
    rect.m_fLeft   = isnan(left) ? 0 : left;
    rect.m_fTop    = isnan(top) ? 0 : top;
    rect.m_fRight  = rect.m_fLeft + (isnan(width) ? 0 : width);
    rect.m_fBottom = rect.m_fTop + (isnan(height) ? 0 : height);

    return rect;
}

bool CanvasHandler::isOutOfBound()
{
    for (CanvasHandler *cur = m_Parent; cur != NULL; cur = cur->m_Parent) {
        if (!cur->m_Overflow) {
            const Rect rect = this->getPlacedRect(), clip = cur->getPlacedRect();

            return rect.m_fRight <= clip.m_fLeft || rect.m_fBottom <= clip.m_fTop
                   || rect.m_fLeft >= clip.m_fRight || rect.m_fTop >= clip.m_fBottom;
        }
    }

    return false;
}

/* The part of |rect| that is in |clip| : empty, and inside of it, when there is none */
static Rect clipRect(const Rect &rect, const Rect &clip)
{
    Rect ret;

    ret.m_fLeft   = nidium_clamp(rect.m_fLeft, clip.m_fLeft, clip.m_fRight);
    ret.m_fTop    = nidium_clamp(rect.m_fTop, clip.m_fTop, clip.m_fBottom);
    ret.m_fRight  = nidium_clamp(rect.m_fRight, ret.m_fLeft, clip.m_fRight);
    ret.m_fBottom = nidium_clamp(rect.m_fBottom, ret.m_fTop, clip.m_fBottom);

    return ret;
}

/* What its parents let it show : the window, and the ones that clip */
Rect CanvasHandler::getViewport()
{
    for (CanvasHandler *cur = m_Parent; cur != NULL; cur = cur->m_Parent) {
        if (!cur->m_Parent) {
            return cur->getPlacedRect();
        }

        if (!cur->m_Overflow) {
            return clipRect(cur->getPlacedRect(), cur->getViewport());
        }
    }

    return this->getPlacedRect();
}

Rect CanvasHandler::getVisibleRect()
{
    CanvasHandler *top = this;

    while (top->m_Parent) {
        top = top->m_Parent;
    }

    if (top != m_NidiumContext->getRootHandler()) {
        /* Not in the window */
        return { 0, 0, 0, 0 };
    }

    return clipRect(this->getPlacedRect(), this->getViewport());
}

bool CanvasHandler::isHidden() const
{
    return (m_Visibility == CANVAS_VISIBILITY_HIDDEN);
}

void CanvasHandler::getChildren(CanvasHandler **out) const
{
    CanvasHandler *cur;
    int i = 0;
    for (cur = m_Children; cur != NULL; cur = cur->m_Next) {
        out[i++] = cur;
    }
}

int CanvasHandler::getCursor()
{
    if (m_Cursor != UIInterface::ARROW) {
        return m_Cursor;
    }

    /* Inherit from parent when default */
    return m_Parent ? m_Parent->getCursor() : UIInterface::ARROW;
}

double CanvasHandler::getScrollRange(bool vertical) const
{
    const float size = vertical ? this->getComputedHeight() : this->getComputedWidth();

    return nidium_max(0, (vertical ? m_Content._height : m_Content._width) - (std::isnan(size) ? 0 : roundf(size)));
}

/* As layerize() does */
void CanvasHandler::measureContent()
{
    const float width = this->getComputedWidth(), height = this->getComputedHeight();
    int right = std::isnan(width) ? 0 : width, bottom = std::isnan(height) ? 0 : height;
    int edgeRight = 0, edgeBottom = 0;

    if (m_ContentHasEdges) {
        edgeRight  = lroundf(YGNodeLayoutGetPadding(m_YogaRef, YGEdgeRight) + YGNodeLayoutGetBorder(m_YogaRef, YGEdgeRight));
        edgeBottom = lroundf(YGNodeLayoutGetPadding(m_YogaRef, YGEdgeBottom) + YGNodeLayoutGetBorder(m_YogaRef, YGEdgeBottom));
    }

    for (CanvasHandler *cur = m_Children; cur != NULL; cur = cur->m_Next) {
        if (cur->m_CoordPosition == COORD_ABSOLUTE || cur->m_CoordPosition == COORD_FIXED
            || cur->m_Visibility != CANVAS_VISIBILITY_VISIBLE) {
            continue;
        }

        if (cur->m_Overflow) {
            cur->measureContent();
        }

        const int childBottom = cur->getComputedTop() + (cur->m_Overflow ? cur->m_Content._height : cur->getComputedHeight());
        const int childRight  = cur->getComputedLeft() + (cur->m_Overflow ? cur->m_Content._width : cur->getComputedWidth());

        bottom = nidium_max(bottom, childBottom + edgeBottom);
        right  = nidium_max(right, childRight + edgeRight);
    }

    if (m_Content._height != bottom) {
        m_Content._height = bottom;
        this->propertyChanged(kContentHeight_Changed);
    }

    if (m_Content._width != right) {
        m_Content._width = right;
        this->propertyChanged(kContentWidth_Changed);
    }
}

void CanvasHandler::scroll(double relX, double relY)
{
    m_NidiumContext->requestFrame();

    if (m_ScrollableY && relY != 0) {
        double max = this->getScrollRange(true);
        /* (what is asked, not the pixel it's on: a slow scroll starts with less than one) */
        double asked = m_Content.scrollTop + relY + m_ScrollRestY;
        double pos   = SnapScroll(m_Content.scrollTop + relY, &m_ScrollRestY);

        if (!m_AllowNegativeScroll && (asked <= 0 || asked >= max)) {
            /* At an end: nothing is left to add later */
            pos           = nidium_clamp(pos, 0, max);
            m_ScrollRestY = 0;
        }

        this->setScrollTop(pos);
    }

    if (m_ScrollableX && relX != 0) {
        double max = this->getScrollRange(false);
        double asked = m_Content.scrollLeft + relX + m_ScrollRestX;
        double pos   = SnapScroll(m_Content.scrollLeft + relX, &m_ScrollRestX);

        if (!m_AllowNegativeScroll && (asked <= 0 || asked >= max)) {
            pos           = nidium_clamp(pos, 0, max);
            m_ScrollRestX = 0;
        }

        this->setScrollLeft(pos);
    }
}

bool CanvasHandler::canScrollBy(double relX, double relY)
{
    /* A scroll that says nothing yet (the start of a gesture): what can scroll at all */
    if (relX == 0 && relY == 0) {
        return this->isScrollable();
    }

    if (fabs(relY) >= fabs(relX)) {
        double max = this->getScrollRange(true);

        return m_ScrollableY && (relY < 0 ? m_Content.scrollTop > 0 : m_Content.scrollTop < max);
    }

    double max = this->getScrollRange(false);

    return m_ScrollableX && (relX < 0 ? m_Content.scrollLeft > 0 : m_Content.scrollLeft < max);
}

void CanvasHandler::scrollFromEvent(InputEvent *ev)
{
    Args arg;
    EventState evState;

    arg[0].set(ev->getType());
    arg[1].set(ev->m_x);
    arg[2].set(ev->m_y);
    arg[3].setDouble(ev->m_ScrollX);  // scrollX
    arg[4].setDouble(ev->m_ScrollY);  // scrollY
    arg[5].set(ev->m_data[2]);  // velocityX
    arg[6].set(ev->m_data[3]);  // velocityY
    arg[7].set(ev->m_data[4]);  // state

    this->fireEventSync<CanvasHandler>(SCROLL_EVENT, arg, &evState);

    if (!evState.defaultPrevented) {
        this->scroll(ev->m_ScrollX, ev->m_ScrollY);
    }
}
// }}}

// {{{ Setters
void CanvasHandler::setCursor(int cursor)
{
    m_Cursor = cursor;
    Nidium::Interface::__NidiumUI->setCursor(
        (UIInterface::CURSOR_TYPE) this->getCursor());
}

void CanvasHandler::setHidden(bool val)
{
    if (val != (m_Visibility == CANVAS_VISIBILITY_HIDDEN)) {
        /*
            Hidden, it drew nothing : where it is wasn't looked at. And
            what its parent scrolls is counted without it.
        */
        this->spilled();
    }

    m_Visibility = (val ? CANVAS_VISIBILITY_HIDDEN : CANVAS_VISIBILITY_VISIBLE);
}

void CanvasHandler::setPropOpacity(float val)
{
    val = nidium_min(1, nidium_max(0, val));

    if (p_Opacity == 0.0 && val != 0.0) {
        /* As when it was hidden */
        this->spilled();
    }

    p_Opacity = val;
}

void CanvasHandler::setZoom(double zoom)
{
    if (zoom != m_Zoom) {
        this->spilled();
    }

    m_Zoom = zoom;
}
// }}}

void CanvasHandler::setScale(double x, double y)
{
    this->recursiveScale(x, y, m_ScaleX, m_ScaleY);
    m_ScaleX = x;
    m_ScaleY = y;
}

/* A context has one canvas, and a canvas one context : each one knows the other */
void CanvasHandler::setContext(CanvasContext *context)
{
    CanvasHandler *previous = context->getHandler();

    if (previous && previous != this && previous->m_Context == context) {
        /* The context of another canvas : that one doesn't have it anymore */
        previous->m_Context = nullptr;
    }

    this->detachContext();

    m_Context = context;
    m_Context->setHandler(this);
    m_Context->translate(p_Coating, p_Coating);
}

void CanvasHandler::detachContext()
{
    if (m_Context && m_Context->getHandler() == this) {
        m_Context->setHandler(nullptr);
    }

    m_Context = nullptr;
    m_Box.reset();
}

bool CanvasHandler::setBox(std::shared_ptr<const BoxStyle> style, std::shared_ptr<Paragraph> text,
                           std::shared_ptr<const BoxContent> content)
{
    if ((m_Context && !m_Box) || this->hasSurfaceSize()) {
        return false;
    }

    if (!style && !text && !content && !m_Box) {
        return true;
    }

    const float reach = style ? style->reach() : 0;

    /* What is drawn around the box (an effect behind it) can be another */
    this->spilled();

    if (!style && !text && !content) {
        this->detachContext();
    } else {
        if (!m_Box) {
            m_Box     = std::make_unique<BoxContext>(this);
            m_Context = m_Box.get();
        }

        m_Box->set(std::move(style), std::move(text), std::move(content));
    }

    if (!this->getBackgroundEffect()) {
        m_Backdrop = BackgroundEffect::Backdrop();
    }

    this->setPropCoating(reach);
    this->invalidate();

    return true;
}

void CanvasHandler::setBackgroundEffect(std::shared_ptr<BackgroundEffect> effect)
{
    m_BackgroundEffect = std::move(effect);
    this->spilled();

    if (!this->getBackgroundEffect()) {
        m_Backdrop = BackgroundEffect::Backdrop();
    }
}

const BackgroundEffect *CanvasHandler::getBackgroundEffect() const
{
    if (m_BackgroundEffect) {
        return m_BackgroundEffect.get();
    }

    return m_Box && m_Box->style() ? m_Box->style()->effect.get() : nullptr;
}

double CanvasHandler::getBackgroundRadius() const
{
    const BackgroundEffect *effect = this->getBackgroundEffect();
    const double width = this->getComputedWidth(), height = this->getComputedHeight();
    const BoxStyle *style = m_Box ? m_Box->style() : nullptr;
    const double own = !style ? 0 : style->radiusPercent ? style->radius / 100 * std::min(width, height) : style->radius;

    return effect ? effect->cornersOf(width, height, own) : 0;
}

CanvasHandler::Insets CanvasHandler::getInsets() const
{
    auto inset = [this](YGEdge edge) {
        return YGNodeLayoutGetPadding(m_YogaRef, edge) + YGNodeLayoutGetBorder(m_YogaRef, edge);
    };

    return { inset(YGEdgeTop), inset(YGEdgeRight), inset(YGEdgeBottom), inset(YGEdgeLeft) };
}

void CanvasHandler::recursiveScale(double x, double y, double oldX, double oldY)
{
    CanvasHandler *cur = this;

    if (!cur->m_Context) return;

    cur->m_Context->setScale(x, y, oldX, oldY);

    for (cur = m_Children; cur != NULL; cur = cur->m_Next) {
        cur->recursiveScale(x, y, oldX, oldY);
    }
}

int32_t CanvasHandler::countChildren() const
{
    return m_nChildren;
}

bool CanvasHandler::containsPoint(float x, float y)
{
    return (x >= getPropLeftAbsolute() && x <= getPropLeftAbsolute() + getComputedWidth()
            && y >= getPropTopAbsolute() && y <= getPropTopAbsolute() + getComputedHeight());
}

void CanvasHandler::unrootHierarchy()
{
}

bool CanvasHandler::checkLoaded(bool async)
{
    if (m_Loaded) {
        Args arg;

        if (async) {
            this->fireEvent<CanvasHandler>(LOADED_EVENT, arg, true);

            return true;
        }

        this->fireEventSync<CanvasHandler>(LOADED_EVENT, arg);
        return true;
    }

    return false;
}

void CanvasHandler::paint()
{
    Args arg;
    m_NidiumContext->statsIncRepaint();

    if (m_Box) {
        m_Box->paint();

        return;
    }

    this->fireEventSync<CanvasHandler>(PAINT_EVENT, arg);
}

void CanvasHandler::contextLost()
{
    Args arg;

    /* The canvas will need to receive the loaded even again to get a new context */
    m_Loaded = false;
    m_NeedPaint = true;
    this->detachContext();

    this->fireEventSync<CanvasHandler>(CONTEXTLOST_EVENT, arg);
}

void CanvasHandler::propertyChanged(EventsChangedProperty property)
{
    Args arg;
    arg[0].set(property);

    switch (property) {
        case kContentWidth_Changed:
            arg[1].set(m_Content._width);
            break;
        case kContentHeight_Changed:
            arg[1].set(m_Content._height);
            break;
        default:
            break;
    }

    this->fireEvent<CanvasHandler>(CHANGE_EVENT, arg, true);
}

// {{{ Events
void CanvasHandler::onDrag(InputEvent *ev, CanvasHandler *target, bool end)
{
    Args arg;

    if (!end) {
        arg[0].set((m_Flags & kDrag_Flag) == 0
                       ? InputEvent::kMouseDragStart_Type
                       : InputEvent::kMouseDrag_Type);
    } else {
        arg[0].set(InputEvent::kMouseDragEnd_Type);
    }

    arg[1].set(ev->m_x);
    arg[2].set(ev->m_y);
    arg[3].set(ev->m_data[0]);
    arg[4].set(ev->m_data[1]);
    arg[5].set(ev->m_x - p_Left.getCachedValue()); // layerX
    arg[6].set(ev->m_y - p_Top.getCachedValue());  // layerY
    arg[7].set(target);            // target
    arg[8].set(ev->m_Modifiers);

    if (!end && (m_Flags & kDrag_Flag) == 0) {
        m_Flags |= kDrag_Flag;
    }

    this->fireEvent<CanvasHandler>(CanvasHandler::MOUSE_EVENT, arg);

    if (!end) {
        arg[0].set(InputEvent::kMouseDragOver_Type);
        arg[7].set(this); // source

        target->fireEvent<CanvasHandler>(CanvasHandler::MOUSE_EVENT, arg);
    }
}

void CanvasHandler::onDrop(InputEvent *ev, CanvasHandler *drop)
{
    Args arg;
    arg[0].set(InputEvent::kMouseDrop_Type);
    arg[1].set(ev->m_x);
    arg[2].set(ev->m_y);
    arg[3].set((int64_t)0);
    arg[4].set((int64_t)0);
    arg[5].set(ev->m_x - p_Left.getCachedValue()); // layerX
    arg[6].set(ev->m_y - p_Top.getCachedValue());  // layerY
    arg[7].set(drop);
    arg[8].set(ev->m_Modifiers);

    this->fireEvent<CanvasHandler>(CanvasHandler::MOUSE_EVENT, arg);
}

void CanvasHandler::checkDrop(InputEvent *ev,
                              Graphics::CanvasHandler *drag)
{
    if (!drag || !(drag->m_Flags & kDrag_Flag)) return;

    CanvasHandler *underneath = this;
    if (CanvasHandler *tmp = ev->getUnderneathCanvas()) {
        underneath = tmp;
    }

    CanvasHandler *target = (drag == this) ? underneath : this;

    drag->onDrag(ev, target, true);
    target->onDrop(ev, drag);

    drag->m_Flags &= ~kDrag_Flag;
}

void CanvasHandler::checkDrag(InputEvent *ev,
                              Graphics::CanvasHandler *drag)
{
    if (!drag) return;

    CanvasHandler *underneath = this;
    if (CanvasHandler *tmp = ev->getUnderneathCanvas()) {
        underneath = tmp;
    }

    drag->onDrag(ev, (this == drag) ? underneath : this);
}

void CanvasHandler::onInputEvent(InputEvent *ev)
{
    InputHandler *inputHandler = m_NidiumContext->getInputHandler();

    switch (ev->getType()) {
        case InputEvent::kTouchScroll_type: {
            int consumed = ev->m_Origin->m_data[5];

            if (consumed) {
                InputEvent::ScrollState state
                    = static_cast<InputEvent::ScrollState>(ev->m_data[4]);

                if (state == InputEvent::kScrollState_end) {
                    inputHandler->setCurrentScrollHandler(nullptr);
                }
                return;
            }

            Graphics::CanvasHandler *scrollHandler
                = inputHandler->getCurrentScrollHandler();

            if (!scrollHandler) {
                return;
            }

            Args args;
            args[0].set(ev->getType());
            args[1].set(ev->m_x);
            args[2].set(ev->m_y);
            args[3].setDouble(ev->m_data[0]); // scrollX
            args[4].setDouble(ev->m_data[1]); // scrollY
            args[5].set(ev->m_data[2]); // velocityX
            args[6].set(ev->m_data[3]); // velocityY
            args[7].set(ev->m_data[4]); // state

            // Mark the event as consumed
            ev->m_Origin->m_data[5] = 1;

            scrollHandler->fireEvent<CanvasHandler>(CanvasHandler::SCROLL_EVENT, args);
            scrollHandler->scroll(ev->m_data[0], ev->m_data[1]);
        } break;
        case InputEvent::kTouchStart_Type:
            inputHandler->setCurrentTouchedHandler(ev->getTouch()->getIdentifier(), this);
            break;
        case InputEvent::kTouchMove_Type:
            /*
                If the touchmove event is received on an handler outside of the
                origin handlers fire the touchmove event of the original handler.
            */
            if (!ev->getTouch()->hasOrigin(this)) {
                Args arg;
                this->onTouch(ev, arg, nullptr);
                ev->getTouch()->getTarget()->fireEvent<CanvasHandler>(CanvasHandler::TOUCH_EVENT, arg);
            }

            this->checkDrag(ev, inputHandler->getCurrentTouchHandler(ev->getTouch()->getIdentifier()));
            break;
        case InputEvent::kTouchEnd_Type: {
            unsigned int id = ev->getTouch()->getIdentifier();

            this->checkDrop(ev, inputHandler->getCurrentTouchHandler(id));
            inputHandler->setCurrentTouchedHandler(id, nullptr);
        } break;

        case InputEvent::kMouseClick_Type:
            if (ev->m_data[0] == 1) { // left click
                inputHandler->setCurrentClickedHandler(this);
            }
            break;
        case InputEvent::kMouseClickRelease_Type:
            if (ev->m_data[0] == 1) {
                this->checkDrop(ev, inputHandler->getCurrentClickedHandler());
                inputHandler->setCurrentClickedHandler(nullptr);
            }
            break;
        case InputEvent::kMouseMove_Type:
            this->checkDrag(ev, inputHandler->getCurrentClickedHandler());
            break;
        default:
            break;
    }

    Nidium::Interface::__NidiumUI->setCursor(
        (UIInterface::CURSOR_TYPE) this->getCursor());
}

void CanvasHandler::onTouch(InputEvent *ev, Args &args, CanvasHandler *handler)
{
    InputHandler *inputHandler = m_NidiumContext->getInputHandler();
    std::shared_ptr<InputTouch> touch = ev->getTouch();

    if (ev->getType() == InputEvent::kTouchStart_Type) {
        if (inputHandler->getCurrentScrollHandler() == handler) {
            Interface::SystemInterface::GetInstance()->stopScrolling();
            inputHandler->setCurrentScrollHandler(nullptr);
        }

        if (!inputHandler->getTouch(ev->getTouch()->getTouchID())) {
            inputHandler->addTouch(ev->getTouch());
        }

        touch->addOrigin(handler);
    } else if (ev->getType() == InputEvent::kTouchEnd_Type) {
        inputHandler->rmTouch(touch->getIdentifier());
    }

    inputHandler->addChangedTouch(touch);

    args[0].set(ev->getType());
    args[1].set(touch.get());

    /*
        Update touch coordinates when they are processed
    */
    touch->x    = ev->m_x;
    touch->y    = ev->m_y;
}

/*
    A scroll of the wheel or of the trackpad, on the canvas under the mouse
    (|this|). What it scrolls is the closest canvas that can move that way: one
    that is at its end lets the one around it scroll, as the scroll views of
    the system do. A gesture keeps what it started with until it ends, its
    momentum included, wherever the mouse goes meanwhile.
*/
void CanvasHandler::handleScroll(InputEvent *ev)
{
    InputHandler *inputHandler = m_NidiumContext->getInputHandler();
    InputEvent *origin         = ev->m_Origin ? ev->m_Origin : ev;

    if (origin->m_data[5] /* consumed */) {
        return;
    }

    origin->m_data[5] = 1;

    bool gesture         = (ev->m_data[6] & InputEvent::kScrollFlag_Gesture) != 0;
    CanvasHandler *target = nullptr;

    if (gesture && ev->m_data[4] != InputEvent::kScrollState_start) {
        target = inputHandler->getCurrentScrollHandler();
    }

    if (!target) {
        for (CanvasHandler *handler = this; handler != NULL; handler = handler->getParent()) {
            if (handler->m_KeepsScroll) {
                break;
            }

            if (handler->canScrollBy(ev->m_ScrollX, ev->m_ScrollY)) {
                target = handler;
                break;
            }
        }

        inputHandler->setCurrentScrollHandler(target);

        if (gesture) {
            inputHandler->scrollGestureStarted();
        }
    }

    if (target) {
        target->scrollFromEvent(ev);
    }
}

/*
    Called by Context whenever there are pending events on this canvas
    Currently only handle mouse, touch & scroll events.
*/
bool CanvasHandler::_handleEvent(InputEvent *ev)
{
    Events canvasEvent = MOUSE_EVENT;

    InputHandler *inputHandler = m_NidiumContext->getInputHandler();

    if (ev->getType() == InputEvent::kScroll_type) {
        this->handleScroll(ev);
        this->onInputEvent(ev);

        return true;
    }

    for (CanvasHandler *handler = this; handler != NULL;
         handler = handler->getParent()) {

        Args arg;

        switch (ev->getType()) {
            case InputEvent::kMouseMove_Type:
            case InputEvent::kMouseClick_Type:
            case InputEvent::kMouseClickRelease_Type:
            case InputEvent::kMouseDoubleClick_Type:
            case InputEvent::kMouseDragStart_Type:
            case InputEvent::kMouseDragEnd_Type:
            case InputEvent::kMouseDragOver_Type:
            case InputEvent::kMouseDrop_Type:
            case InputEvent::kMouseDrag_Type:
            case InputEvent::kMouseWheel_Type:
                arg[0].set(ev->getType());
                arg[1].set(ev->m_x);
                arg[2].set(ev->m_y);
                arg[3].set(ev->m_data[0]);     // xrel
                arg[4].set(ev->m_data[1]);     // yrel

                if (ev->getType() == InputEvent::kMouseWheel_Type) {
                    /* Not whole numbers: what the system says the wheel turned by */
                    arg[3].setDouble(ev->m_ScrollX);
                    arg[4].setDouble(ev->m_ScrollY);
                }

                arg[5].set(ev->m_x - p_Left.getCachedValue()); // layerX
                arg[6].set(ev->m_y - p_Top.getCachedValue());  // layerY
                arg[7].set(this);              // target
                arg[8].set(ev->m_Modifiers);

                if (ev->getType() == InputEvent::kMouseClick_Type
                        && ev->m_data[0] == 1
                        && inputHandler->getCurrentScrollHandler() == handler) {
                    Interface::SystemInterface::GetInstance()->stopScrolling();
                    inputHandler->setCurrentScrollHandler(nullptr);
                }
                break;
            case InputEvent::kTouchScroll_type: {
                if (!handler->isScrollable() || ev->m_Origin->m_data[5] /* consumed */) {
                    continue;
                }

                canvasEvent = SCROLL_EVENT;

                arg[0].set(ev->getType());
                arg[1].set(ev->m_x);
                arg[2].set(ev->m_y);

                /*
                    Set a flag on the original event to mark it as consumed
                */
                ev->m_Origin->m_data[5] = 1;

                arg[3].setDouble(ev->m_data[0]); // scrollX
                arg[4].setDouble(ev->m_data[1]); // scrollY
                arg[5].set(ev->m_data[2]); // velocityX
                arg[6].set(ev->m_data[3]); // velocityY
                arg[7].set(ev->m_data[4]); // state

                inputHandler->setCurrentScrollHandler(handler);
            } break;
            case InputEvent::kTouchStart_Type:
            case InputEvent::kTouchEnd_Type:
            case InputEvent::kTouchMove_Type: {
                /*
                    If the handler isn't one of the handlers that
                    received the touchstart event ignore it.
                 */
                if (ev->getType() != InputEvent::kTouchStart_Type &&
                        !ev->getTouch()->hasOrigin(handler)) {
                    continue;
                }

                canvasEvent = TOUCH_EVENT;

                this->onTouch(ev, arg, handler);
            } break;
        }

        EventState evState;
        handler->fireEventSync<CanvasHandler>(canvasEvent, arg, &evState);

        if (canvasEvent == SCROLL_EVENT) {
            if (!evState.defaultPrevented) {
                handler->scroll(ev->m_data[0], ev->m_data[1]);
            }
            // Scroll event does not bubble
            break;
        }

        if (evState.stopped) {
            // stopPropagation() has been called on the event
            break;
        }
    }

    this->onInputEvent(ev);

    return true;
}
// }}}


CanvasHandler::~CanvasHandler()
{
    /* (its tree deletes the canvases of its boxes, which are children of this one : before they are listed) */
    if (m_DisplayTree) {
        m_DisplayTree->hostIsGone();
    }

    /* (which deletes the bar this one has when it scrolls) */
    if (m_DisplayNode) {
        m_DisplayNode->canvasIsGone();
    }

    CanvasHandler *cur = m_Children, *cnext;

    /*
        The context is another JS object, that can outlive this one : its
        surface can be taken by another canvas later, and it would tell a
        canvas that doesn't exist.
    */
    this->detachContext();

    removeFromParent();

    /* all children got orphaned :(*/
    while (cur != NULL) {
        // ndm_logf(NDM_LOG_WARN, "CanvasHandler", "A canvas got orphaned (%p)", cur);
        cnext = cur->m_Next;
        cur->removeFromParent();
        cur = cnext;
    }

    /* A gesture that scrolled it goes on without it */
    if (m_NidiumContext->getInputHandler()->getCurrentScrollHandler() == this) {
        m_NidiumContext->getInputHandler()->setCurrentScrollHandler(nullptr);
    }

    m_NidiumContext->m_CanvasListIdx.erase(m_Identifier.idx);

    if (m_Identifier.str) {
        m_NidiumContext->m_CanvasList.erase(m_Identifier.str);
        free(m_Identifier.str);
    }

    YGNodeFree(m_YogaRef);
}

} // namespace Graphics
} // namespace Nidium
