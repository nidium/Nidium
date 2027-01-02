/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <cmath>
#include <optional>
#include "include/core/SkBBHFactory.h"
#include "include/core/SkPicture.h"
#include "include/core/SkPictureRecorder.h"

#include "Graphics/CanvasHandler.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#include "Binding/JSApi.h"

#include "Interface/SystemInterface.h"
#include "Binding/JSCanvas2DContext.h"
#include "Graphics/Animation.h"
#include "Graphics/BoxContext.h"
#include "Graphics/BoxLayers.h"
#include "Graphics/DisplayTree.h"
#include "Graphics/Hash.h"
#include "Graphics/KeptTextures.h"
#include "Graphics/NodeMemory.h"
#include "Graphics/Paragraph.h"

using Nidium::Core::Args;
using Nidium::Frontend::Context;
using Nidium::Frontend::InputEvent;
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
    : m_Context(NULL),
      m_Overflow(true), m_Parent(NULL), m_Children(NULL), m_Next(NULL),
      m_Prev(NULL), m_Last(NULL), m_Flags(0), m_nChildren(0),
      m_CoordPosition(COORD_DEFAULT), m_Visibility(CANVAS_VISIBILITY_VISIBLE),
      m_Zoom(1.0), m_ScaleX(1.0), m_ScaleY(1.0),
      m_AllowNegativeScroll(false), m_NidiumContext(nctx),
      m_Loaded(!lazyLoad), m_Cursor(UIInterface::ARROW)
{
    NodeMemory::Add(NodeMemory::kCanvas);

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

    m_YogaRef = YGNodeNewWithConfig(LayoutConfig());

    YGNodeSetContext(m_YogaRef, this);

    YGNodeStyleSetPositionType(m_YogaRef, YGPositionTypeRelative);


    if (p_Width >= 0) {
        YGNodeStyleSetWidth(m_YogaRef, p_Width);
    }

    if (p_Height >= 0) {
        YGNodeStyleSetHeight(m_YogaRef, p_Height);
    }

    YGNodeStyleSetOverflow(m_YogaRef, YGOverflowScroll);
    YGNodeStyleSetMinWidth(m_YogaRef, p_MinWidth);
    YGNodeStyleSetMinHeight(m_YogaRef, p_MinHeight);


    /* NaN when the size is left to the layout : not a valid int */
    float contentWidth  = p_Width;
    float contentHeight = p_Height;

    m_Content.width  = isnan(contentWidth) ? 0 : static_cast<int>(contentWidth);
    m_Content.height = isnan(contentHeight) ? 0 : static_cast<int>(contentHeight);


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

/* The least it can be : its longest word (Yoga asks with a width of 0), or as high as its lines are at |width| */
static YGSize MeasureLeast(YGNodeConstRef node, float width, YGMeasureMode widthMode,
                           float height, YGMeasureMode heightMode)
{
    if (widthMode == YGMeasureModeAtMost && width == 0) {
        CanvasHandler *handler = static_cast<CanvasHandler *>(YGNodeGetContext(node));
        Paragraph *paragraph   = handler ? handler->getMeasure() : nullptr;

        return { paragraph ? paragraph->minContent() : 0, 0 };
    }

    return MeasureParagraph(node, width, widthMode, height, heightMode);
}

/* The baseline of its first line, for what is aligned on baselines */
static float BaselineOfParagraph(YGNodeConstRef node, float width, float height)
{
    CanvasHandler *handler = static_cast<CanvasHandler *>(YGNodeGetContext(node));
    Paragraph *paragraph   = handler ? handler->getMeasure() : nullptr;
    skia::textlayout::Paragraph *text = paragraph ? paragraph->get() : nullptr;

    return text ? text->getAlphabeticBaseline() : height;
}

/* The same for a canvas that has a size of its own */
static YGSize MeasureNatural(YGNodeConstRef node,
                             float width,
                             YGMeasureMode widthMode,
                             float height,
                             YGMeasureMode heightMode)
{
    const CanvasHandler *handler
        = static_cast<CanvasHandler *>(YGNodeGetContext(node));
    const SkSize size = handler->getNaturalSize();
    const float ratio = handler->getNaturalRatio();

    if (ratio > 0 && widthMode == YGMeasureModeExactly) {
        return { width, width / ratio };
    }

    if (ratio > 0 && heightMode == YGMeasureModeExactly) {
        return { height * ratio, height };
    }

    return { size.width(), size.height() };
}

bool CanvasHandler::setNaturalSize(float width, float height, float ratio)
{
    if ((m_nChildren != 0 && ratio <= 0) || m_Measure) {
        this->clearNaturalSize();
        return false;
    }

    const SkSize size = SkSize::Make(width, height);

    if (!m_HasNatural || size != m_Natural || ratio != m_NaturalRatio) {
        m_Natural      = size;
        m_NaturalRatio = ratio;
        m_HasNatural   = true;

        YGNodeSetKeepsProportions(m_YogaRef, ratio > 0);
        YGNodeSetMeasureFunc(m_YogaRef, MeasureNatural);
        /* (not rounded as a text is) */
        YGNodeSetNodeType(m_YogaRef, YGNodeTypeDefault);
        YGNodeMarkDirty(m_YogaRef);
    }

    return true;
}

void CanvasHandler::hasChild()
{
    if (m_NaturalRatio <= 0) {
        this->clearNaturalSize();
    }
}

void CanvasHandler::clearNaturalSize()
{
    if (!m_HasNatural) {
        return;
    }

    m_HasNatural   = false;
    m_NaturalRatio = 0;
    YGNodeMarkDirty(m_YogaRef);
    YGNodeSetKeepsProportions(m_YogaRef, false);
    YGNodeSetMeasureFunc(m_YogaRef, nullptr);
}

void CanvasHandler::setMeasure(std::shared_ptr<Paragraph> paragraph)
{
    if (paragraph && m_nChildren != 0) {
        /* Yoga only measures leaves */
        return;
    }

    if (paragraph) {
        this->clearNaturalSize();
    } else if (m_HasNatural) {
        return;
    }

    m_Measure   = std::move(paragraph);
    m_TextMoved = true;

    if (m_Measure) {
        YGNodeSetMeasureFunc(m_YogaRef, MeasureParagraph);
        YGNodeSetMinContentMeasureFunc(m_YogaRef, MeasureLeast);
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

YGConfigRef CanvasHandler::LayoutConfig()
{
    static YGConfigRef config = nullptr;

    if (config == nullptr) {
        config = YGConfigNew();
        /* Yoga keeps its old mistakes unless it's told not to : what CSS says, with the minimum sizes that are automatic */
        YGConfigSetErrata(config, YGErrataNone);
        /* A basis in percents ("flex: 1" is 0%) is the size of the content while the one of the container isn't known */
        YGConfigSetExperimentalFeatureEnabled(config, YGExperimentalFeatureWebFlexBasis, true);
        YGConfigSetPointScaleFactor(config, Interface::SystemInterface::GetInstance()->backingStorePixelRatio());
    }

    return config;
}

bool CanvasHandler::HasFractionalPixels()
{
    const float ratio = Interface::SystemInterface::GetInstance()->backingStorePixelRatio();

    return ratio != floorf(ratio);
}

void CanvasHandler::SetLayoutRatio(float ratio)
{
    YGConfigSetPointScaleFactor(LayoutConfig(), ratio);
}

void CanvasHandler::setLayoutFrom(YGNodeConstRef from,
                                  std::shared_ptr<const MathLengths> lengths)
{
    YGNodeCopyStyle(m_YogaRef, from);
    m_Lengths = std::move(lengths);
    this->setFixedInParent(false);
    this->setClipsContent(YGNodeStyleGetOverflow(from) != YGOverflowVisible);

    if (!m_ContentHasEdges) {
        m_ContentHasEdges = true;
        this->spilled();
    }
}

void CanvasHandler::computeLayoutPositions()
{
    const float width = p_Width, height = p_Height;

    if (YGNodeIsDirty(m_YogaRef) || width != m_LaidWidth
        || height != m_LaidHeight) {
        m_LaidWidth  = width;
        m_LaidHeight = height;
        s_Changes++;
    }

    YGNodeCalculateLayout(m_YogaRef, width, height, YGDirectionLTR);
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

}

void CanvasHandler::setId(const char *str)
{
    if (!str) {
        return;
    }

    this->forgetId();

    m_NidiumContext->m_CanvasList.set(str, this);
    m_Identifier.str = strdup(str);
}

/* Another canvas may have been given the same id since : it keeps it */
void CanvasHandler::forgetId()
{
    if (!m_Identifier.str) {
        return;
    }

    if (m_NidiumContext->m_CanvasList.get(m_Identifier.str) == this) {
        m_NidiumContext->m_CanvasList.erase(m_Identifier.str);
    }

    free(m_Identifier.str);
    m_Identifier.str = nullptr;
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

void CanvasHandler::setSize(float width, float height)
{
    Animation::Release(this, AnimatedProperty::kWidth);
    Animation::Release(this, AnimatedProperty::kHeight);

    p_Width.setIsPercentageValue(false);
    p_Height.setIsPercentageValue(false);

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

void CanvasHandler::fitContext()
{
    const float width = p_Width.getCachedValue(), height = p_Height.getCachedValue();

    if (m_Context && !this->hasSurfaceSize() && !std::isnan(width) && !std::isnan(height)) {
        m_Context->setSize(width + p_Coating * 2, height + p_Coating * 2);
    }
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
    if (m_Box && HasFractionalPixels()) {
        /* A box kept as an image starts on a pixel : 4 points are a whole number of them with every scale of Windows */
        coating = ceilf(coating / 4) * 4;
    }

    if (coating == p_Coating) {
        return;
    }

    const float before = p_Coating;

    p_Coating = nidium_max(coating, 0);
    this->spilled();

    if (m_Context && !this->hasSurfaceSize()) {
        m_Context->translate(-before, -before);

        /* The size the layout gave : a canvas whose style has no size has no other */
        this->fitContext();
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

    if (value != m_Content.scrollLeft) {
        this->touched();
    }

    m_Content.scrollLeft = value;
}

void CanvasHandler::setScrollTop(double value)
{
    if (value < 0 && !m_AllowNegativeScroll) value = 0;

    if (m_Overflow && value != m_Content.scrollTop) {
        this->spilled();
    }

    if (value != m_Content.scrollTop) {
        this->touched();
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
    uint32_t index        = 0;
    CanvasHandler *before = insert->m_Prev, *after = ref;

    /* Counted from the nearest end : what is added to a list is often put before its last canvas, its bar */
    while (before && after) {
        before = before->m_Prev;
        after  = after->m_Next;
        index++;
    }

    if (before) {
        index = m_nChildren - index;
    }

    this->hasChild();
    YGNodeInsertChild(m_YogaRef, insert->m_YogaRef, index);

    insert->m_Parent = this;
    m_nChildren++;
    this->joinRun(insert);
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
    this->hasChild();
    YGNodeInsertChild(m_YogaRef, insert->m_YogaRef, position == POSITION_BACK ? 0 : m_nChildren);

    insert->m_Parent = this;
    m_nChildren++;
    this->joinRun(insert);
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

    LeaveRun(this);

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

}

/* What is out of it isn't walked, null when all is */
static const Rect *CullOf(const LayerizeContext &context)
{
    return !context.m_Whole ? context.m_Clip : context.m_ClippedInside ? &context.m_Inside : nullptr;
}

/*
    A canvas that is translucent, or that moves, with all it has : its opacity is the one of all of it at once
    (Context::m_Groups), and what moves can be drawn once (Context::movesAsOne()).
*/
class CanvasHandler::Whole
{
public:
    Whole(CanvasHandler *canvas, LayerizeContext &context, const std::vector<ComposeContext> &list, float width, float height)
        : m_Canvas(canvas), m_List(list)
    {
        Frontend::Context *nidium = canvas->m_NidiumContext;
        const bool transformed    = canvas->isTransformed();
        const float opacity       = canvas->p_Opacity;
        const uint64_t scope      = transformed ? context.m_Scope->id : 0;
        const bool moved          = transformed && canvas->m_ScopeId && canvas->m_ScopeId != scope;
        const bool faded          = canvas->m_nChildren && canvas->m_LastOpacity != opacity;
        const int outer           = context.m_Group;

        if (opacity < 1 && canvas->m_nChildren) {
            m_Group = context.m_Group = nidium->addGroup(canvas, opacity, outer, list.size());
        }

        /* (in something that moves already, it's in the texture of that one, with its transform) */
        if (!context.m_Whole && !canvas->m_MostlyKept
            && (transformed || faded || m_Group >= 0)
            && nidium->movesAsOne(canvas, moved || faded, faded || m_Group >= 0,
                                  canvas->m_ScopeContent)
            /* (what the last walk found, close enough : its real size is looked at when it's composed) */
            && nidium->canKeep(width + canvas->m_InkLeft + canvas->m_InkRight,
                               height + canvas->m_InkTop
                                   + canvas->m_InkBottom)) {
            context.m_Whole         = true;
            context.m_ClippedInside = false;
            m_Unit = nidium->addUnit(canvas, context.m_Scope, transformed ? nullptr : context.m_Clip, m_Group, outer, list.size());
        }

        m_Counts                = transformed || m_Group >= 0 || m_Unit >= 0;
        m_ListedBefore          = nidium->listed();
        m_KeptBefore            = nidium->keptTextures().cost();
        m_SkippedBefore         = nidium->keptTextures().skipped();
        canvas->m_ScopeId       = scope;
        canvas->m_LastOpacity   = opacity;
        canvas->m_ScopeContent  = 0;
    }

    ~Whole()
    {
        if (m_Counts) {
            const KeptTextures &textures
                = m_Canvas->m_NidiumContext->keptTextures();
            const size_t kept = textures.cost() - m_KeptBefore;

            m_Canvas->m_ScopeContent = m_Canvas->m_NidiumContext->listed()
                                       - m_ListedBefore + textures.skipped()
                                       - m_SkippedBefore;

            if (m_Canvas->m_ScopeContent > 0) {
                /* (it is itself, when it's kept) */
                m_Canvas->m_MostlyKept
                    = kept * 2 >= m_Canvas->m_ScopeContent && kept > 0;
            }

            m_Canvas->m_NidiumContext->endWhole(m_Group, m_Unit, m_List.size());
        }
    }

    Whole(const Whole &) = delete;
    Whole &operator=(const Whole &) = delete;

    int group() const
    {
        return m_Group;
    }

private:
    CanvasHandler *m_Canvas;
    const std::vector<ComposeContext> &m_List;
    size_t m_ListedBefore = 0, m_KeptBefore = 0, m_SkippedBefore = 0;
    int m_Group = -1, m_Unit = -1;
    bool m_Counts = false;
};

void CanvasHandler::takeSize(float width, float height)
{
    /*
        Check if we need to resize the element.
        p_Width|Height alternative values hold the last computed Yoga value.

        This will trigger an onResize event on the element
    */
    if (width != p_Width.getCachedValue() || height != p_Height.getCachedValue()) {
        p_Width.setCachedValue(width);
        p_Height.setCachedValue(height);
        this->deviceSetSize(width, height);
        m_NeedPaint = true;
        this->changed();
    }

    /* (the flag of Yoga is for layerize() to clear) */
    if (m_Box && (m_TextMoved || YGNodeGetHasNewLayout(m_YogaRef))) {
        this->placeText(width, height);
    }
}

void CanvasHandler::paintIfNeeded()
{
    if (m_NeedPaint) {
        m_NeedPaint = false;
        this->paint();
    }
}

SkRect CanvasHandler::imageRect(const SkImage *image, const SkIPoint &origin, float ratio) const
{
    /* A surface with its own size is stretched to its canvas */
    if (this->hasSurfaceSize()) {
        return SkRect::MakeWH(this->getComputedWidth() * ratio, this->getComputedHeight() * ratio);
    }

    /* The image starts before the canvas when it has more (deformed vertices) */
    return SkRect::MakeXYWH(origin.x(), origin.y(), image->width(), image->height());
}

/* Is all that |picture| draws in its rectangle */
static bool DrawsInside(const SkPicture *picture)
{
    /* Recorded again with room around it, by what finds the bounds of each thing it draws */
    const SkRect bounds = picture->cullRect(), room = bounds.makeOutset(bounds.width() + 100, bounds.height() + 100);
    SkRTreeFactory factory;
    SkPictureRecorder recorder;

    picture->playback(recorder.beginRecording(room, &factory));

    return bounds.contains(recorder.finishRecordingAsPicture()->cullRect());
}

bool CanvasHandler::drawsInside(const SkPicture *picture, bool now)
{
    const uint32_t id = picture->uniqueID();

    if (m_InsideOf != id) {
        m_InsideOf    = id;
        m_InsideKnown = false;

        if (!now) {
            return false;
        }
    }

    if (!m_InsideKnown) {
        m_Inside      = DrawsInside(picture);
        m_InsideKnown = true;
    }

    return m_Inside;
}

/*
    A color that one of its canvases, of the same size and opaque, hides : it isn't drawn. Each of the two would have a part
    of its opacity where their edge is in the middle of a pixel (a transform), and the color would show around the other.
*/
bool CanvasHandler::isCovered() const
{
    if (!m_Box || !m_Children || m_BackgroundEffect || !m_Box->isOnlyColor()) {
        return false;
    }

    const CanvasHandler *child = m_Children;

    while (child && !child->isDrawn()) {
        child = child->m_Next;
    }

    /* Its layers come last : the only part that isn't a comparison */
    return child && child->m_Box && child->p_Opacity == 1
           && !child->isTransformed()
           && child->m_CoordPosition != COORD_ABSOLUTE
           && child->m_CoordPosition != COORD_FIXED
           && YGNodeLayoutGetLeft(child->m_YogaRef) == this->shownScroll(false)
           && YGNodeLayoutGetTop(child->m_YogaRef) == this->shownScroll(true)
           && YGNodeLayoutGetWidth(child->m_YogaRef)
                  == YGNodeLayoutGetWidth(m_YogaRef)
           && YGNodeLayoutGetHeight(child->m_YogaRef)
                  == YGNodeLayoutGetHeight(m_YogaRef)
           && child->m_Box->isOpaque();
}

/* What the buttons of the window are over, when they are drawn here */
void CanvasHandler::tellWindow(const LayerizeContext &layerContext)
{
    if (!m_NidiumContext->hasWindowButtons()) {
        return;
    }

    Rect seen;

    seen.m_fLeft   = p_Left.getCachedValue();
    seen.m_fTop    = p_Top.getCachedValue();
    seen.m_fRight  = p_Width.getCachedValue() + seen.m_fLeft;
    seen.m_fBottom = p_Height.getCachedValue() + seen.m_fTop;

    /* What shows of it */
    if (layerContext.m_Clip
        && !seen.intersect(
            layerContext.m_Clip->m_fLeft, layerContext.m_Clip->m_fTop,
            layerContext.m_Clip->m_fRight, layerContext.m_Clip->m_fBottom)) {
        return;
    }

    if (layerContext.m_Scope) {
        /* The rectangle around it, once it's turned */
        const SkRect around
            = layerContext.m_Scope->toWindow.mapRect(SkRect::MakeLTRB(
                seen.m_fLeft, seen.m_fTop, seen.m_fRight, seen.m_fBottom));

        seen.m_fLeft   = around.left();
        seen.m_fTop    = around.top();
        seen.m_fRight  = around.right();
        seen.m_fBottom = around.bottom();
    }

    m_NidiumContext->tellSection(seen);

    if (const BoxStyle *style = this->boxStyle(); style && p_Opacity >= 0.5) {
        m_NidiumContext->paintedUnderButtons(seen, style->mainColor());
    }
}

/*
    A canvas that is drawn from its texture (KeptTextures) : the walk doesn't go into it, or what it finds there is only for the
    buttons of the window. The list has one item for all of it.
*/
class CanvasHandler::DrawnKept
{
public:
    DrawnKept(CanvasHandler *canvas, std::vector<ComposeContext> &list)
        : m_Canvas(canvas), m_List(list)
    {
    }

    ~DrawnKept()
    {
        if (m_Item.kept) {
            m_List.resize(m_From, m_Item);
            m_Canvas->m_NidiumContext->leaveInside(m_Groups);
            m_Canvas->m_NidiumContext->setListed(m_Listed + 1);
            m_List.push_back(m_Item);
        }
    }

    DrawnKept(const DrawnKept &)            = delete;
    DrawnKept &operator=(const DrawnKept &) = delete;

    /* True when there is nothing to walk for */
    bool start(LayerizeContext &context, float left, float top)
    {
        Frontend::Context *nidium = m_Canvas->m_NidiumContext;
        KeptTextures &textures    = nidium->keptTextures();
        Kept *kept                = m_Canvas->m_Kept;

        /* Each walk has to see it */
        nidium->notInSection(true);

        if (!context.m_Whole) {
            const SkRect box = SkRect::MakeXYWH(
                left, top, m_Canvas->p_Width.getCachedValue(),
                m_Canvas->p_Height.getCachedValue());
            const float around = m_Canvas->reach();
            SkRect ink         = box.makeOutset(around, around);

            if (kept->small.image && m_Canvas->m_Overflow) {
                ink.join(kept->small.bounds.makeOffset(left, top));
            }

            if (!context.m_Clip
                || context.m_Clip->checkIntersect(ink.left(), ink.top(),
                                                  ink.right(), ink.bottom())) {
                m_Item.kept = textures.textureFor(
                    kept,
                    context.m_Scope ? context.m_Scope->asked : SkMatrix::I(),
                    left, top);
            }
        }

        textures.count(kept, m_Item.kept != nullptr);
        context.m_InKept = context.m_InKept || textures.isStill(kept);

        if (!m_Item.kept) {
            return false;
        }

        m_From   = m_List.size();
        m_Groups = nidium->groupsInside();
        m_Listed = nidium->listed();

        m_Item.handler  = m_Canvas;
        m_Item.left     = left;
        m_Item.top      = top;
        m_Item.opacity  = m_Canvas->p_Opacity;
        m_Item.needClip = context.m_Clip != nullptr;
        m_Item.clip     = context.m_Clip ? *context.m_Clip : Rect();
        m_Item.scope    = context.m_Scope;
        m_Item.group    = context.m_Group;

        if (nidium->hasWindowButtons() && this->isUnderButtons(context)) {
            /* All of it is walked, but nothing in it is on its own */
            context.m_Whole = true;

            return false;
        }

        return true;
    }

private:
    bool isUnderButtons(const LayerizeContext &context) const
    {
        const SkRect ink
            = m_Item.kept->bounds.makeOffset(m_Item.left, m_Item.top);
        const float left
            = m_Canvas->m_NidiumContext->getRootHandler()
                  ->p_Width.getCachedValue()
              - BoxWindowButtons::kWidth * BoxWindowButtons::kCount;

        return (context.m_Scope ? context.m_Scope->toWindow.mapRect(ink) : ink)
            .intersects(SkRect::MakeXYWH(
                left, 0, BoxWindowButtons::kWidth * BoxWindowButtons::kCount,
                BoxWindowButtons::kHeight));
    }

    CanvasHandler *m_Canvas;
    std::vector<ComposeContext> &m_List;
    ComposeContext m_Item = {};
    size_t m_From = 0, m_Groups = 0, m_Listed = 0;
};

/*
    What the walk finds in a canvas that has many is kept, and is one item of the list of the next frames, for as long as nothing in
    it changes and it's given the same place and the same clip : they go through what changed, whatever the rest is. It's kept from
    the second walk that finds the same : what moves at each frame costs what it did.
*/
class CanvasHandler::InSection
{
public:
    /*
        |changed| : since |keyAt| of the slot, whether what is in it is another one. |slot| : null when it's not worth it. |list| is where
        it goes.
    */
    template<typename Changed>
    InSection(CanvasHandler *canvas,
              SectionSlot *slot,
              const LayerizeContext &context,
              std::vector<ComposeContext> &list,
              const float place[4],
              size_t least,
              const Changed &changed)
        : m_Nidium(canvas->m_NidiumContext), m_Slot(slot), m_Outer(list),
          m_List(&list), m_Least(least)
    {
        /* NIDIUM_NO_SECTIONS=1 goes through all the canvases (to compare) */
        static const bool never = getenv("NIDIUM_NO_SECTIONS") != nullptr;

        if (!slot || never) {
            return;
        }

        const std::shared_ptr<Frontend::FrameSection> before
            = slot->nothing ? slot->nothing : slot->section.lock();

        slot->section.reset();
        slot->nothing.reset();

        const uint64_t key = KeyOf(context, place, m_Nidium);
        /* (always asked : it looks at the layout) */
        const bool other = changed(slot->keyAt),
                   still = slot->key == key && !other;

        slot->key   = key;
        slot->keyAt = s_WalkedAt;

        if (!still) {
            slot->never = false;
            return;
        }

        bool verified = false;

        if (before) {
            switch (m_Nidium->takeSection(before, list)) {
                case Frontend::Context::kSection_Taken:
                    this->keep(before);
                    m_Taken = true;
                    return;
                case Frontend::Context::kSection_Drawn:
                    /* It costs as much as going through it when it's for nothing each time */
                    slot->from = m_Nidium->getWalk() + 30;
                    return;
                case Frontend::Context::kSection_Verify:
                    verified = true;
                    break;
                case Frontend::Context::kSection_Other:
                    break;
            }
        }

        if (!slot->never && m_Nidium->getWalk() >= slot->from) {
            m_Section = m_Nidium->openSection(
                canvas, context.m_Scope, verified ? before : nullptr, &m_List);
        }
    }

    ~InSection()
    {
        if (m_Section
            && m_Nidium->closeSection(m_Section, m_Outer, m_Least,
                                      &m_Slot->never)) {
            this->keep(m_Section);
        }
    }

    InSection(const InSection &)            = delete;
    InSection &operator=(const InSection &) = delete;

    /* It's in the list, there is nothing to walk for */
    bool isTaken() const
    {
        return m_Taken;
    }

    /* Where what is found goes */
    std::vector<ComposeContext> &list() const
    {
        return *m_List;
    }

private:
    /* All that a walk gives to a canvas, and what the pixels are made with */
    static uint64_t KeyOf(const LayerizeContext &context,
                          const float place[4],
                          Frontend::Context *nidium)
    {
        uint64_t key = Mix(
            context.m_Scope ? context.m_Scope->id : 1,
            (context.m_Clip ? 1 : 0) | (context.m_InKept ? 2 : 0)
                | (nidium->hasWindowButtons() ? 4 : 0)
                | static_cast<uint64_t>(SkiaContext::DeviceGeneration()) << 8);

        for (float value :
             { context.m_pLeft, context.m_pTop, place[0], place[1], place[2],
               place[3], nidium->keptTextures().ratio() }) {
            key = MixFloat(key, value);
        }

        if (const Rect *clip = context.m_Clip) {
            for (double value : { clip->m_fLeft, clip->m_fTop, clip->m_fRight,
                                  clip->m_fBottom }) {
                key = MixFloat(key, static_cast<float>(value));
            }
        }

        return key ? key : 1;
    }

    void keep(const std::shared_ptr<Frontend::FrameSection> &section)
    {
        m_Slot->section = section;

        if (Frontend::Context::IsNothing(*section)) {
            m_Slot->nothing = section;
        }
    }

    Frontend::Context *m_Nidium;
    SectionSlot *m_Slot;
    std::vector<ComposeContext> &m_Outer;
    std::vector<ComposeContext> *m_List;
    std::shared_ptr<Frontend::FrameSection> m_Section;
    size_t m_Least;
    bool m_Taken = false;
};

/* How many children a run has when it's made, and at most, and the children it takes for them to be worth it */
static constexpr int kRun = 32, kMostRun = 64, kManyChildren = 64;

void CanvasHandler::makeRuns()
{
    std::shared_ptr<Run> run;

    m_RunsMissing = false;

    for (CanvasHandler *child = m_Children; child; child = child->m_Next) {
        if (child->m_Run) {
            run = nullptr;
            continue;
        }

        if (!run || run->count == kRun) {
            run            = std::make_shared<Run>();
            run->first     = child;
            run->changedAt = s_Changes;
        }

        run->last = child;
        run->count++;
        child->m_Run = run;
    }
}

void CanvasHandler::joinRun(CanvasHandler *child)
{
    const CanvasHandler *before = child->m_Prev, *after = child->m_Next;
    std::shared_ptr<Run> run = before && before->m_Run ? before->m_Run
                               : after                 ? after->m_Run
                                                       : nullptr;

    child->m_Run = run;

    if (!run) {
        m_RunsMissing = true;
        return;
    }

    if (run->first == after) {
        run->first = child;
    }

    if (run->last == before) {
        run->last = child;
    }

    run->changedAt = ++s_Changes;

    if (++run->count > kMostRun) {
        /* Others are made of it */
        CanvasHandler *next = run->first;

        for (int i = run->count; i > 0; i--, next = next->m_Next) {
            next->m_Run = nullptr;
        }

        m_RunsMissing = true;
    }
}

/* (while it's still between its siblings) */
void CanvasHandler::LeaveRun(CanvasHandler *child)
{
    const std::shared_ptr<Run> run = std::move(child->m_Run);

    child->m_Run = nullptr;

    if (!run) {
        return;
    }

    if (run->first == child) {
        run->first = child->m_Next;
    }

    if (run->last == child) {
        run->last = child->m_Prev;
    }

    run->count--;
    run->changedAt = ++s_Changes;
}

bool CanvasHandler::HasOtherLayout(Run *run)
{
    uint64_t hash = 1;
    bool other    = false;
    int left      = run->count;

    for (const CanvasHandler *child = run->first; child && left > 0;
         child                      = child->m_Next, left--) {
        for (float edge : { YGNodeLayoutGetLeft(child->m_YogaRef),
                            YGNodeLayoutGetTop(child->m_YogaRef),
                            YGNodeLayoutGetWidth(child->m_YogaRef),
                            YGNodeLayoutGetHeight(child->m_YogaRef) }) {
            hash = MixFloat(hash, edge);
        }

        other = other
                || (child->m_nChildren > 0
                    && YGNodeGetHasNewLayoutInside(child->m_YogaRef));
    }

    other       = other || hash != run->layout;
    run->layout = hash;

    return other;
}

void CanvasHandler::layerize(LayerizeContext &layerContext,
                             std::vector<ComposeContext> &found,
                             uint64_t frame)
{
    CanvasHandler *cur;
    Rect nclip;

    if (!this->isDrawn()) {
        return;
    }

    float tmpLeft, tmpTop;
    float nwidth, nheight;

    /* Read the values from Yoga */
    if (!getDimensions(&nwidth, &nheight, &tmpLeft, &tmpTop)) {
        nlog("Could get dimensions");
        /* Couldn't read one of the value */
        return;
    }

    this->takeSize(nwidth, nheight);

    ContentExtent content(this, p_Width.getCachedValue(), p_Height.getCachedValue());

    /* Where its children are placed from, for the ones the walk doesn't go to (place()) */
    m_Placed             = m_NidiumContext->getPlacement();
    m_ChildrenLeft       = tmpLeft + layerContext.m_pLeft;
    m_ChildrenTop        = tmpTop + layerContext.m_pTop;
    m_ChildrenScrollLeft = -this->shownScroll(false);
    m_ChildrenScrollTop  = -this->shownScroll(true);

    /* From here the places are still the ones of the layout, and the clip is what shows of it there */
    Rect scopeClip;

    /* What follows is in the scope of |own|, and so is the clip. False when nothing can be seen in it */
    auto enterScope = [&](const SkMatrix &own, const SkMatrix *onPixels) {
        const TransformScope *scope = m_NidiumContext->addScope(
            own, layerContext.m_Scope, layerContext.m_Clip,
            layerContext.m_Whole,
            layerContext.m_ClippedInside ? &layerContext.m_Inside : nullptr,
            onPixels);
        SkMatrix back;

        if (!scope->own.invert(&back)) {
            return false;
        }

        auto inScope = [&back](const Rect &clip) {
            const SkRect shown = back.mapRect(SkRect::MakeLTRB(clip.m_fLeft, clip.m_fTop, clip.m_fRight, clip.m_fBottom));

            return Rect{ .m_fLeft = shown.left(), .m_fTop = shown.top(), .m_fRight = shown.right(), .m_fBottom = shown.bottom() };
        };

        if (layerContext.m_Clip) {
            scopeClip           = inScope(*layerContext.m_Clip);
            layerContext.m_Clip = &scopeClip;
        }

        if (layerContext.m_Whole && layerContext.m_ClippedInside) {
            layerContext.m_Inside = inScope(layerContext.m_Inside);
        }

        layerContext.m_Scope = scope;

        return true;
    };

    if (this->isTransformed()) {
        const bool inWindow = m_CoordPosition == COORD_ABSOLUTE;

        if (!enterScope(this->transformMatrix(
                            tmpLeft + (inWindow ? 0 : layerContext.m_pLeft),
                            tmpTop + (inWindow ? 0 : layerContext.m_pTop),
                            nwidth, nheight),
                        nullptr)) {
            return;
        }
    }

    /* (what moves as a whole is drawn in the pixels of its own texture) */
    if (m_Kept && layerContext.m_Layer && layerContext.m_Scope
        && !layerContext.m_Whole && m_CoordPosition != COORD_ABSOLUTE) {
        const SkMatrix &around = layerContext.m_Scope->toWindow;
        const float ratio      = m_NidiumContext->keptTextures().ratio();
        SkMatrix pixels
            = SkMatrix::Concat(SkMatrix::Scale(ratio, ratio), around),
            back;

        if (KeptTextures::OnPixels(
                &pixels,
                SkRect::MakeXYWH(layerContext.m_pLeft + tmpLeft,
                                 layerContext.m_pTop + tmpTop, nwidth, nheight))
            && around.invert(&back)) {
            const SkMatrix toWindow = SkMatrix::Concat(
                SkMatrix::Scale(1 / ratio, 1 / ratio), pixels);

            if (!enterScope(SkMatrix::Concat(back, toWindow), &toWindow)) {
                return;
            }
        }
    }

    DrawnKept drawnKept(this, found);

    if (m_Kept && layerContext.m_Layer && m_CoordPosition != COORD_ABSOLUTE) {
        const float left = layerContext.m_pLeft + tmpLeft,
                    top  = layerContext.m_pTop + tmpTop;

        if (drawnKept.start(layerContext, left, top)) {
            p_Left.setCachedValue(left);
            p_Top.setCachedValue(top);

            return;
        }
    }

    /* What the canvases it has make with it, whatever returns from here */
    Whole whole(this, layerContext, found, nwidth, nheight);

    /* Fewer canvases cost nothing to go through */
    static constexpr uint32_t kLeastListed = 16;
    const float place[] = { tmpLeft, tmpTop, nwidth, nheight };
    /* What moves or is translucent as a whole is for each walk, and the canvas of the window is all of the list */
    const bool sections = layerContext.m_Layer && !layerContext.m_Whole
                          && layerContext.m_Group < 0;

    if (!sections || m_nChildren == 0 || m_Listed < kLeastListed) {
        if (m_Slot) {
            m_Slot.reset();
        }
    } else if (!m_Slot) {
        m_Slot = std::make_unique<SectionSlot>();
    }

    std::optional<InSection> section;

    /* (most have none, a canvas without children first) */
    if (m_Slot) {
        section.emplace(this, m_Slot.get(), layerContext, found, place,
                        kLeastListed / 2, [this](uint64_t since) {
                            return m_ChangedAt > since
                                   || YGNodeGetHasNewLayoutInside(m_YogaRef);
                        });
    }

    if (section && section->isTaken()) {
        p_Left.setCachedValue(
            (m_CoordPosition != COORD_ABSOLUTE ? layerContext.m_pLeft : 0.)
            + tmpLeft);
        p_Top.setCachedValue(
            (m_CoordPosition != COORD_ABSOLUTE ? layerContext.m_pTop : 0.)
            + tmpTop);

        if (m_Kept) {
            KeptTextures::CheckLayout(m_Kept);
        }

        YGNodeSetHasNewLayout(m_YogaRef, false);

        return;
    }

    const size_t listedBefore = m_NidiumContext->listed();

    m_Listed = 0;

    std::vector<ComposeContext> &compList = section ? section->list() : found;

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

        const Rect *cull = CullOf(layerContext);

        willDraw = (!cull || m_CoordPosition == COORD_ABSOLUTE
                    || (cull->checkIntersect(
                      p_Left.getCachedValue() - reach, p_Top.getCachedValue() - reach,
                      p_Left.getCachedValue() + reach + YGNodeLayoutGetWidth(m_YogaRef),
                      p_Top.getCachedValue() + reach + YGNodeLayoutGetHeight(m_YogaRef))));

        if (willDraw && !m_Loaded) {
            m_Loaded = true;
            this->checkLoaded();
        }

        if (willDraw) {

            ComposeContext compctx
                = { .handler  = this,
                    .left     = p_Left.getCachedValue() - p_Coating,
                    .top      = p_Top.getCachedValue() - p_Coating,
                    .opacity  = whole.group() >= 0 ? 1. : p_Opacity,
                    .needClip = (m_CoordPosition != COORD_ABSOLUTE
                                 && layerContext.m_Clip),
                    .clip = layerContext.m_Clip ? *layerContext.m_Clip : Rect(),
                    .scope = layerContext.m_Scope,
                    .group = layerContext.m_Group,
                    .whole
                    = layerContext.m_Whole && m_CoordPosition != COORD_ABSOLUTE,
                    .clippedInside = layerContext.m_ClippedInside,
                    .inside        = layerContext.m_Inside,
                    .kept          = nullptr,
                    .inKept        = layerContext.m_InKept };

            if (m_Context) {
                m_Context->markFrame(frame);
            }

            /*
                A canvas has no context (and no surface) until something is
                drawn on it : it still gets the paint
                event during which its context can be created.
            */
            this->tellWindow(layerContext);

            /* XXX: This could mutate the current state
               of the canvas since it enter the JS */

            this->paintIfNeeded();

            /*
                The JS callback could have removed
                the canvas from its parent
            */
            if (!m_Parent) {
                return;
            }

            /* Nothing to compose without a context, but what is drawn behind the canvas */
            if ((m_Context || this->getBackgroundEffect())
                && !this->isCovered()) {
                if (m_Context) {
                    m_Context->markFrame(frame);
                }

                if (!m_NidiumContext->isInSection()) {
                    /* Nothing to tell */
                } else if (this->getBackgroundEffect()) {
                    /* What it reads is under it, in the whole list */
                    m_NidiumContext->notInSection(true);
                } else if (!m_Box) {
                    m_NidiumContext->foreignInSection(m_Context);
                }

                compList.push_back(std::move(compctx));
                m_NidiumContext->setListed(m_NidiumContext->listed() + 1);
            }
        }
    }

    if (!m_Overflow && layerContext.m_Whole) {
        const float left = p_Left.getCachedValue(), top = p_Top.getCachedValue();
        const float right = left + p_Width.getCachedValue(), bottom = top + p_Height.getCachedValue();

        if (!layerContext.m_ClippedInside) {
            layerContext.m_ClippedInside = true;
            layerContext.m_Inside        = { .m_fLeft = left, .m_fTop = top, .m_fRight = right, .m_fBottom = bottom };
        } else if (!layerContext.m_Inside.intersect(left, top, right, bottom)) {
            return;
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
            if (!layerContext.m_Whole) {
                return;
            }

            /* Nothing of them shows now, but they move with it */
            layerContext.m_Clip->m_fRight  = layerContext.m_Clip->m_fLeft;
            layerContext.m_Clip->m_fBottom = layerContext.m_Clip->m_fTop;
        }
    }

    const Rect *cull = CullOf(layerContext);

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
    if (m_Overflow && m_InkKnown && cull
        && layerContext.m_Layer != this && m_CoordPosition != COORD_ABSOLUTE
        && !YGNodeGetHasNewLayout(m_YogaRef)
        && !cull->checkIntersect(
            p_Left.getCachedValue() - m_InkLeft - 1,
            p_Top.getCachedValue() - m_InkTop - 1,
            p_Left.getCachedValue() + YGNodeLayoutGetWidth(m_YogaRef)
                + m_InkRight + 1,
            p_Top.getCachedValue() + YGNodeLayoutGetHeight(m_YogaRef)
                + m_InkBottom + 1)) {
        return;
    }

    const bool sameRows = m_RowsFrom && m_InkKnown && cull && layerContext.m_Layer != this
                          && m_Zoom == 1.0 && !YGNodeGetHasNewLayout(m_YogaRef);

    if (m_Kept) {
        /* Its textures are of the layout before */
        KeptTextures::CheckLayout(m_Kept);
    }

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
        m_ChildrenScrollLeft = -this->shownScroll(false);
        m_ChildrenScrollTop  = -this->shownScroll(true);
        cur = m_Children;

        /* (in what scrolls its children, where they are shown from) */
        float rowsTo = 0;
        bool inRows  = sameRows && m_RowsFrom;

        if (inRows) {
            auto bottomOf = [](const CanvasHandler *row) {
                return YGNodeLayoutGetTop(row->m_YogaRef) + YGNodeLayoutGetHeight(row->m_YogaRef);
            };
            const float base = tmpTop + layerContext.m_pTop + m_ChildrenScrollTop;
            const float from = cull->m_fTop - base - m_RowsReach - 2;

            rowsTo = cull->m_fBottom - base + m_RowsReach + 2;
            cur    = m_RowsFrom;

            while (cur->m_Prev && bottomOf(cur->m_Prev) >= from) {
                cur = cur->m_Prev;
            }

            while (cur->m_Next && cur->m_Next != m_RowsEnd && bottomOf(cur) < from) {
                cur = cur->m_Next;
            }

            m_RowsFrom = cur;
            /* The others are as they were */
            content.right     = nidium_max(content.right, m_Content.width);
            content.bottom    = nidium_max(content.bottom, m_Content.height);
            ink[0]            = -m_InkLeft;
            ink[1]            = -m_InkTop;
            ink[2]            = YGNodeLayoutGetWidth(m_YogaRef) + m_InkRight;
            ink[3]            = YGNodeLayoutGetHeight(m_YogaRef) + m_InkBottom;
        }

        auto contextOf = [&](float offsetLeft, float offsetTop) {
            return LayerizeContext{
                .m_Layer         = layerContext.m_Layer,
                .m_pLeft         = tmpLeft + layerContext.m_pLeft + offsetLeft,
                .m_pTop          = tmpTop + layerContext.m_pTop + offsetTop,
                .m_Group         = layerContext.m_Group,
                .m_Clip          = layerContext.m_Clip,
                .m_Scope         = layerContext.m_Scope,
                .m_Whole         = layerContext.m_Whole,
                .m_ClippedInside = layerContext.m_ClippedInside,
                .m_Inside        = layerContext.m_Inside,
                .m_InKept        = layerContext.m_InKept
            };
        };

        auto walkChild
            = [&](CanvasHandler *child, std::vector<ComposeContext> &list,
                  float *around, bool *known, ContentExtent *extent) {
                  const bool scrolled = child->m_CoordPosition != COORD_FIXED;
                  const float offsetLeft = scrolled ? m_ChildrenScrollLeft : 0,
                              offsetTop  = scrolled ? m_ChildrenScrollTop : 0;
                  LayerizeContext ctx    = contextOf(offsetLeft, offsetTop);

                  child->layerize(ctx, list, frame);

                  if (*known && !child->addInk(offsetLeft, offsetTop, around)) {
                      *known = false;
                  }

                  /*
                Incrementaly check the bottom/right most children
                in order to compute the contentHeight/Width
            */
                  if (ContentExtent::Counts(child)) {
                      extent->add(child);
                  }
                  /* restore the old clip (layerize could have altered it) */
                  if (layerContext.m_Clip != NULL) {
                      memcpy(layerContext.m_Clip, &tmpClip, sizeof(Rect));
                  }
              };

        const bool runs = sections && m_nChildren >= kManyChildren;
        const bool laid = YGNodeGetHasNewLayoutInside(m_YogaRef);

        if (sections) {
            /* (the next walk that has sections looks at it) */
            YGNodeSetHasNewLayoutInside(m_YogaRef, false);
        }

        if (sections && !runs && m_Children->m_Run) {
            /* There aren't as many anymore */
            for (CanvasHandler *child = m_Children; child;
                 child                = child->m_Next) {
                child->m_Run = nullptr;
            }

            m_RunsMissing = true;
        }

        if (runs) {
            if (m_RunsMissing) {
                this->makeRuns();
            }

            if (inRows && cur->m_Run) {
                /* All of it, or nothing */
                cur = cur->m_Run->first;
            }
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

            /* The one that has it stays there, whatever a listener does */
            const std::shared_ptr<Run> run = runs ? cur->m_Run : nullptr;

            if (!run || run->first != cur) {
                walkChild(cur, compList, ink, &inkKnown, &content);
                continue;
            }

            LayerizeContext ctx
                = contextOf(m_ChildrenScrollLeft, m_ChildrenScrollTop);
            const float from[]
                = { m_ChildrenScrollLeft, m_ChildrenScrollTop, 0, 0 };
            InSection part(this, &run->slot, ctx, compList, from, 0,
                           [&run, laid](uint64_t since) {
                               const bool other = (laid || run->layout == 0)
                                                  && HasOtherLayout(run.get());

                               return other || run->changedAt > since;
                           });

            if (part.isTaken()) {
                if (laid) {
                    CanvasHandler *child = run->first;

                    for (int left = run->count; child && left > 0;
                         child    = child->m_Next, left--) {
                        if (child->m_Kept) {
                            KeptTextures::CheckLayout(child->m_Kept);
                        }

                        YGNodeSetHasNewLayout(child->m_YogaRef, false);
                    }
                }

                cur = run->last;
            } else {
                ContentExtent extent = content;
                float around[4] = { INFINITY, INFINITY, -INFINITY, -INFINITY };
                bool known      = true;

                extent.right = extent.bottom = 0;

                for (;; cur = cur->m_Next) {
                    walkChild(cur, part.list(), around, &known, &extent);

                    if (!cur->m_Next || cur->m_Next->m_Run != run) {
                        break;
                    }
                }

                std::copy(around, around + 4, run->ink);
                run->inkKnown = known;
                run->right    = extent.right;
                run->bottom   = extent.bottom;
            }

            /* The first that isn't in the rows is in it */
            inRows = inRows && !(m_RowsEnd && m_RowsEnd->m_Run == run);

            ink[0]         = nidium_min(ink[0], run->ink[0]);
            ink[1]         = nidium_min(ink[1], run->ink[1]);
            ink[2]         = nidium_max(ink[2], run->ink[2]);
            ink[3]         = nidium_max(ink[3], run->ink[3]);
            inkKnown       = inkKnown && run->inkKnown;
            content.right  = nidium_max(content.right, run->right);
            content.bottom = nidium_max(content.bottom, run->bottom);
        }
    }
    if (!sameRows) {
        this->findRows();
    }

    m_Listed = static_cast<uint32_t>(m_NidiumContext->listed() - listedBefore);
    m_InkKnown  = inkKnown;
    m_InkLeft   = -ink[0];
    m_InkTop    = -ink[1];
    m_InkRight  = ink[2] - YGNodeLayoutGetWidth(m_YogaRef);
    m_InkBottom = ink[3] - YGNodeLayoutGetHeight(m_YogaRef);

    this->setContentExtent(content);
}

// {{{ Getters
int CanvasHandler::getContentWidth() const
{
    return m_Content.width;
}

int CanvasHandler::getContentHeight() const
{
    return m_Content.height;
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
    m_ChildrenScrollLeft = -this->shownScroll(false);
    m_ChildrenScrollTop  = -this->shownScroll(true);
}

void CanvasHandler::touched()
{
    this->changed();
    KeptTextures::Touched(this);
}

void CanvasHandler::changed()
{
    s_Changes++;

    /* One that changed since the last walk told its parents (a new parent was told too, by addChild()) */
    for (CanvasHandler *cur = this; cur && cur->m_ChangedAt <= s_WalkedAt;
         cur                = cur->m_Parent) {
        cur->m_ChangedAt = s_Changes;

        if (cur->m_Run) {
            cur->m_Run->changedAt = s_Changes;
        }
    }
}

void CanvasHandler::setKept(bool kept)
{
    if (kept == (m_Kept != nullptr)) {
        return;
    }

    if (kept) {
        m_NidiumContext->keptTextures().add(this);
    } else {
        m_NidiumContext->keptTextures().remove(this);
    }

    /* (nothing else shows, but the walk is what finds the ones that need a texture) */
    this->changed();
    m_NidiumContext->requestFrame();
}

void CanvasHandler::takeLayout()
{
    float width, height, left, top;

    if (!this->hasInk() || !this->getDimensions(&width, &height, &left, &top)) {
        return;
    }

    this->takeSize(width, height);

    if (m_Kept) {
        /* What the walk knew of it is of another layout, and its textures too */
        KeptTextures::CheckLayout(m_Kept);
        YGNodeSetHasNewLayout(m_YogaRef, false);
        m_InkKnown = false;
    }

    for (CanvasHandler *child = m_Children; child; child = child->m_Next) {
        child->takeLayout();
    }
}

bool CanvasHandler::distanceToWindow(float *distance)
{
    const Rect place = this->getPlacedRect();
    SkRect rect = SkRect::MakeLTRB(place.m_fLeft, place.m_fTop, place.m_fRight,
                                   place.m_fBottom);
    const CanvasHandler *root = m_NidiumContext->getRootHandler();

    for (CanvasHandler *cur = this;; cur = cur->m_Parent) {
        if (!cur || !cur->isDrawn()) {
            return false;
        }

        if (cur == root) {
            break;
        }

        if (cur->isTransformed()) {
            const Rect at = cur->getPlacedRect();

            rect = cur->transformMatrix(at.m_fLeft, at.m_fTop,
                                        YGNodeLayoutGetWidth(cur->m_YogaRef),
                                        YGNodeLayoutGetHeight(cur->m_YogaRef))
                       .mapRect(rect);
        }
    }

    const float across
        = nidium_max(nidium_max(-rect.right(),
                                rect.left() - root->p_Width.getCachedValue()),
                     0.f),
        down
        = nidium_max(nidium_max(-rect.bottom(),
                                rect.top() - root->p_Height.getCachedValue()),
                     0.f);

    *distance = across + down;

    return !rect.isEmpty() && std::isfinite(*distance);
}

void CanvasHandler::spilled(bool inside)
{
    if (inside) {
        this->touched();
    } else {
        this->changed();

        if (m_Parent) {
            m_Parent->touched();
        }
    }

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

        if (cur->isTransformed()) {
            float ink[4] = { INFINITY, INFINITY, -INFINITY, -INFINITY };

            if (cur->addInk(0, 0, ink) && ink[1] <= ink[3]) {
                m_RowsReach = nidium_max(m_RowsReach, nidium_max(at - ink[1], ink[3] - to));
            }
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
    if (!this->isDrawn()) {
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

    SkRect drawn = SkRect::MakeLTRB(left - out[0], top - out[1], left + width + out[2], top + height + out[3]);

    if (this->isTransformed()) {
        /* (the walk places it on whole points, setTransform() calls spilled()) */
        drawn = this->transformMatrix(floorf(left), floorf(top), width, height).mapRect(drawn);
    }

    ink[0] = nidium_min(ink[0], drawn.left() + scrolledLeft);
    ink[1] = nidium_min(ink[1], drawn.top() + scrolledTop);
    ink[2] = nidium_max(ink[2], drawn.right() + scrolledLeft);
    ink[3] = nidium_max(ink[3], drawn.bottom() + scrolledTop);

    return true;
}

void CanvasHandler::absolutePosition(double *left, double *top)
{
    if (m_CoordPosition == COORD_ABSOLUTE) {
        *top  = this->getPropTop();
        *left = this->getPropLeft();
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

    *top  = ctop;
    *left = cleft;
}

void CanvasHandler::setWindowDrag(WindowDrag drag)
{
    if (m_WindowDrag != drag) {
        m_WindowDrag = drag;
        m_NidiumContext->windowDragSaid();
    }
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

bool CanvasHandler::inkOf(SkRect *ink, int *budget) const
{
    const float width = YGNodeLayoutGetWidth(m_YogaRef), height = YGNodeLayoutGetHeight(m_YogaRef), around = this->reach();

    if (--*budget < 0 || isnan(width) || isnan(height) || m_Zoom != 1.0) {
        return false;
    }

    *ink = SkRect::MakeLTRB(-around, -around, width + around, height + around);

    if (m_InkKnown && m_Overflow) {
        *ink = SkRect::MakeLTRB(-m_InkLeft, -m_InkTop, width + m_InkRight, height + m_InkBottom);
        return true;
    }

    for (const CanvasHandler *child = m_Overflow ? m_Children : nullptr; child; child = child->m_Next) {
        const float left = YGNodeLayoutGetLeft(child->m_YogaRef), top = YGNodeLayoutGetTop(child->m_YogaRef);
        SkRect own;

        if (child->isOutOfFlow() || isnan(left) || isnan(top) || !child->inkOf(&own, budget)) {
            return false;
        }

        own.offset(left, top);

        if (child->isTransformed()) {
            own = child->transformMatrix(left, top, YGNodeLayoutGetWidth(child->m_YogaRef), YGNodeLayoutGetHeight(child->m_YogaRef))
                      .mapRect(own);
        }

        ink->join(own.makeOffset(-this->shownScroll(false), -this->shownScroll(true)));
    }

    return true;
}

bool CanvasHandler::mayShow(const std::vector<StyleTransform> &way)
{
    /* What isn't drawn where the layout says by a few points (a shadow that is changed at the same time) */
    static constexpr float kAround = 40;

    if (this->isOutOfFlow() || !m_Parent) {
        return true;
    }

    for (const CanvasHandler *cur = m_Parent; cur; cur = cur->m_Parent) {
        if (cur->m_Parent && cur->isOutOfFlow()) {
            return true;
        }
    }

    SkRect ink;
    int budget = 64;

    if (!this->inkOf(&ink, &budget)) {
        return true;
    }

    const Rect place  = this->getPlacedRect();
    const float width = YGNodeLayoutGetWidth(m_YogaRef), height = YGNodeLayoutGetHeight(m_YogaRef);

    ink.offset(place.m_fLeft, place.m_fTop);

    if (way.empty()) {
        if (this->isTransformed()) {
            ink = this->transformMatrix(place.m_fLeft, place.m_fTop, width, height).mapRect(ink);
        }

        return this->mayShowThrough(ink.makeOutset(kAround, kAround));
    }

    /* Between two of the places it's known at, it's no further from them than they are from each other */
    SkRect all;
    SkPoint before[4];
    float step = 0;

    for (size_t i = 0; i < way.size(); i++) {
        const SkMatrix matrix = way[i].matrix(place.m_fLeft, place.m_fTop, width, height);
        const SkRect at       = matrix.mapRect(ink);
        SkPoint corners[4]    = { { ink.fLeft, ink.fTop }, { ink.fRight, ink.fTop }, { ink.fRight, ink.fBottom }, { ink.fLeft, ink.fBottom } };

        matrix.mapPoints(corners);

        for (int j = 0; j < 4 && i > 0; j++) {
            step = nidium_max(step, SkPoint::Distance(corners[j], before[j]));
        }

        std::copy(corners, corners + 4, before);

        if (i == 0) {
            all = at;
        } else {
            all.join(at);
        }
    }

    return this->mayShowThrough(all.makeOutset(step + kAround, step + kAround));
}

bool CanvasHandler::mayShowThrough(SkRect rect)
{
    for (CanvasHandler *cur = m_Parent; cur; cur = cur->m_Parent) {
        const Rect place = cur->getPlacedRect();

        /* What it clips is clipped in its own places, before its transform */
        if ((!cur->m_Overflow || !cur->m_Parent)
            && !rect.intersect(SkRect::MakeLTRB(place.m_fLeft, place.m_fTop, place.m_fRight, place.m_fBottom))) {
            return false;
        }

        if (cur->isTransformed()) {
            const SkMatrix matrix = cur->transformMatrix(place.m_fLeft, place.m_fTop, YGNodeLayoutGetWidth(cur->m_YogaRef),
                                                         YGNodeLayoutGetHeight(cur->m_YogaRef));

            if (matrix.hasPerspective()) {
                return true;
            }

            rect = matrix.mapRect(rect);
        }
    }

    return true;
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

    return nidium_max(0, (vertical ? m_Content.height : m_Content.width)
                             - (std::isnan(size) ? 0 : roundf(size)));
}

/* Its text can go out of its box, or not anymore */
void CanvasHandler::placeText(float width, float height)
{
    const Insets insets = this->getInsets();
    const float inside[4]
        = { insets.top, insets.right, insets.bottom, insets.left };

    m_TextMoved = false;

    if (m_Box->placeText(width, height, inside, !m_Overflow)) {
        const BoxStyle *style = m_Box->style();
        const float reach     = style ? style->reach() : 0;

        this->setPropCoating(nidium_max(reach, m_Box->textReach()));
    }
}

CanvasHandler::ContentExtent::ContentExtent(const CanvasHandler *canvas, int width, int height)
    : right(width), bottom(height)
{
    if (canvas->m_Box) {
        right  = nidium_max(right, static_cast<int>(canvas->m_Box->textRight()));
        bottom = nidium_max(bottom, static_cast<int>(canvas->m_Box->textBottom()));
    }

    if (canvas->m_ContentHasEdges) {
        const YGNodeRef node = canvas->m_YogaRef;

        m_EdgeRight  = lroundf(YGNodeLayoutGetPadding(node, YGEdgeRight) + YGNodeLayoutGetBorder(node, YGEdgeRight));
        m_EdgeBottom = lroundf(YGNodeLayoutGetPadding(node, YGEdgeBottom) + YGNodeLayoutGetBorder(node, YGEdgeBottom));
    }
}

bool CanvasHandler::ContentExtent::Counts(const CanvasHandler *child)
{
    return child->m_CoordPosition != COORD_ABSOLUTE && child->m_CoordPosition != COORD_FIXED
           && child->m_Visibility == CANVAS_VISIBILITY_VISIBLE;
}

void CanvasHandler::ContentExtent::add(CanvasHandler *child)
{
    const int childBottom = child->getComputedTop()
                            + (child->m_Overflow ? child->m_Content.height
                                                 : child->getComputedHeight());
    const int childRight  = child->getComputedLeft()
                            + (child->m_Overflow ? child->m_Content.width
                                                 : child->getComputedWidth());

    bottom = nidium_max(bottom, childBottom + m_EdgeBottom);
    right  = nidium_max(right, childRight + m_EdgeRight);
}

void CanvasHandler::setContentExtent(const ContentExtent &content)
{
    if (m_Content.height != content.bottom) {
        m_Content.height = content.bottom;
        this->propertyChanged(kContentHeight_Changed);
    }

    if (m_Content.width != content.right) {
        m_Content.width = content.right;
        this->propertyChanged(kContentWidth_Changed);
    }
}

/* As layerize() does */
void CanvasHandler::measureContent()
{
    const float width = this->getComputedWidth(), height = this->getComputedHeight();

    if (m_Box && !std::isnan(width) && !std::isnan(height)) {
        this->placeText(width, height);
    }

    ContentExtent content(this, std::isnan(width) ? 0 : width, std::isnan(height) ? 0 : height);

    for (CanvasHandler *cur = m_Children; cur != NULL; cur = cur->m_Next) {
        if (!ContentExtent::Counts(cur)) {
            continue;
        }

        if (cur->m_Overflow) {
            cur->measureContent();
        }

        content.add(cur);
    }

    this->setContentExtent(content);
}

void CanvasHandler::scroll(double relX, double relY)
{
    m_NidiumContext->requestFrame();

    if (m_ScrollableY && relY != 0) {
        /* The user takes over */
        Animation::Release(this, AnimatedProperty::kScrollTop);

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
        Animation::Release(this, AnimatedProperty::kScrollLeft);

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

    if (ev->m_data[6] & InputEvent::kScrollFlag_Gesture) {
        if (!evState.defaultPrevented) {
            this->scrollByGesture(ev);
        }

        /* (whatever a listener says) */
        if (ev->m_data[4] == InputEvent::kScrollState_end) {
            this->releaseBounce();
        }
    } else if (!evState.defaultPrevented) {
        this->stopBounce();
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

    if (val != p_Opacity) {
        this->changed();

        if (m_Parent) {
            /* (its own is the one its texture is drawn with) */
            m_Parent->touched();
        }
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

// {{{ Transform
int CanvasHandler::s_Transforms = 0;

void CanvasHandler::setTransform(const CanvasTransform &transform)
{
    if (transform == this->getTransform()) {
        return;
    }

    if (!m_Transform) {
        m_Transform = std::make_unique<CanvasTransform>();
        s_Transforms++;
    }

    *m_Transform = transform;

    if (transform == CanvasTransform()) {
        m_Transform.reset();
        s_Transforms--;
    }

    this->spilled(false);
}

SkMatrix CanvasHandler::transformMatrix(float left, float top, float width, float height) const
{
    const CanvasTransform &transform = this->getTransform();
    const float x = left + (isnan(width) ? 0 : width) * transform.originX,
                y = top + (isnan(height) ? 0 : height) * transform.originY;
    SkMatrix matrix = SkMatrix::Translate(x + transform.translateX, y + transform.translateY);

    if (transform.rotation != 0) {
        matrix.preRotate(transform.rotation);
    }

    matrix.preScale(transform.scaleX, transform.scaleY);
    matrix.preTranslate(-x, -y);

    if (!transform.style.isIdentity()) {
        matrix.preConcat(transform.style.matrix(left, top, isnan(width) ? 0 : width, isnan(height) ? 0 : height));
    }

    return matrix;
}

bool CanvasHandler::undoTransform(float *x, float *y)
{
    if (!this->isTransformed()) {
        return true;
    }

    this->place();

    SkMatrix back;

    if (!this->transformMatrix(p_Left.getCachedValue(), p_Top.getCachedValue(), this->getComputedWidth(),
                               this->getComputedHeight()).invert(&back)) {
        return false;
    }

    const SkPoint point = back.mapPoint({ *x, *y });

    *x = point.x();
    *y = point.y();

    return true;
}

bool CanvasHandler::windowToLayout(float *x, float *y)
{
    if (s_Transforms == 0) {
        return true;
    }

    return (!m_Parent || m_Parent->windowToLayout(x, y)) && this->undoTransform(x, y);
}

void CanvasHandler::layoutTo(const CanvasHandler *until, SkRect *rect)
{
    if (s_Transforms == 0) {
        return;
    }

    for (CanvasHandler *cur = this; cur && cur != until; cur = cur->m_Parent) {
        if (cur->isTransformed()) {
            cur->place();
            *rect = cur->transformMatrix(cur->p_Left.getCachedValue(), cur->p_Top.getCachedValue(),
                                         cur->getComputedWidth(), cur->getComputedHeight()).mapRect(*rect);
        }
    }
}

void CanvasHandler::layerPoint(const InputEvent *ev, int64_t *x, int64_t *y)
{
    float left = ev->m_x, top = ev->m_y;

    /* The walk doesn't go everywhere (the textures of KeptTextures) */
    this->place();

    if (this->windowToLayout(&left, &top) && s_Transforms != 0) {
        /* In the middle of what the inverse is known to */
        left = roundf(left * 1000) / 1000;
        top  = roundf(top * 1000) / 1000;
    }

    *x = static_cast<int64_t>(left - p_Left.getCachedValue());
    *y = static_cast<int64_t>(top - p_Top.getCachedValue());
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
        previous->changed();
    }

    this->detachContext();
    this->changed();
    m_Context = context;
    m_Context->setHandler(this);
    m_Context->translate(p_Coating, p_Coating);
}

void CanvasHandler::detachContext()
{
    if (m_Context && m_Context->getHandler() == this) {
        m_Context->setHandler(nullptr);
    }

    this->changed();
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

    float reach = style ? style->reach() : 0;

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
        /* As it was, until the next frame says where it is */
        reach       = nidium_max(reach, m_Box->textReach());
        m_TextMoved = true;
    }

    if (!this->getBackgroundEffect()) {
        m_Backdrop = BackgroundEffect::Backdrop();
    }

    this->setPropCoating(reach);
    this->invalidate();

    return true;
}

void CanvasHandler::wearBox(std::shared_ptr<const BoxStyle> style)
{
    if (style == m_Worn) {
        return;
    }

    this->spilled();
    m_Worn = std::move(style);

    if (!this->getBackgroundEffect()) {
        m_Backdrop = BackgroundEffect::Backdrop();
    }

    this->setPropCoating(m_Worn ? m_Worn->reach() : 0);
    this->invalidate();
}

const BoxStyle *CanvasHandler::boxStyle() const
{
    return m_Box ? m_Box->style() : m_Worn.get();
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

    const BoxStyle *style = this->boxStyle();

    return style ? style->effect.get() : nullptr;
}

SkRRect CanvasHandler::getBackgroundShape() const
{
    const BackgroundEffect *effect = this->getBackgroundEffect();
    const BoxStyle *style          = this->boxStyle();

    return effect ? effect->shapeOf(this->getComputedWidth(),
                                    this->getComputedHeight(),
                                    style ? style->corners : BoxCorners())
                  : SkRRect::MakeEmpty();
}

void CanvasHandler::setInBox(bool in)
{
    if (in != m_InBox) {
        m_InBox = in;
        this->invalidate();
    }
}

void CanvasHandler::setCorners(const BoxCorners &corners)
{
    if (corners != (m_Corners ? *m_Corners : BoxCorners())) {
        m_Corners
            = corners.any() ? std::make_unique<BoxCorners>(corners) : nullptr;
        this->invalidate();
    }
}

SkRRect CanvasHandler::innerShape() const
{
    if (!m_InBox || !m_Parent || !m_Parent->m_Corners) {
        return SkRRect::MakeEmpty();
    }

    const Insets insets = m_Parent->getInsets();
    const float inside[4]
        = { insets.top, insets.right, insets.bottom, insets.left };
    SkRRect shape = BoxCorners::Inside(
        m_Parent->m_Corners->of(SkRect::MakeWH(m_Parent->getComputedWidth(),
                                               m_Parent->getComputedHeight())),
        inside);

    shape.offset(-insets.left, -insets.top);

    return shape.isRect() ? SkRRect::MakeEmpty() : shape;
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
            arg[1].set(m_Content.width);
            break;
        case kContentHeight_Changed:
            arg[1].set(m_Content.height);
            break;
        default:
            break;
    }

    this->fireEvent<CanvasHandler>(CHANGE_EVENT, arg, true);
}



CanvasHandler::~CanvasHandler()
{
    s_Changes++;

    NodeMemory::Add(-NodeMemory::kCanvas);
    Animation::Forget(this);
    m_NidiumContext->bouncing(this, false);
    this->setKept(false);

    if (m_Transform) {
        s_Transforms--;
    }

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

    m_NidiumContext->getInputHandler()->forget(this);

    m_NidiumContext->m_CanvasListIdx.erase(m_Identifier.idx);

    this->forgetId();

    YGNodeFree(m_YogaRef);
}

} // namespace Graphics
} // namespace Nidium
