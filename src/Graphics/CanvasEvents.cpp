/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/CanvasHandler.h"

#include "Binding/JSCanvas2DContext.h"

using Nidium::Core::Args;
using Nidium::Frontend::InputEvent;
using Nidium::Frontend::InputHandler;
using Nidium::Interface::UIInterface;

namespace Nidium {
namespace Graphics {

/*
    The canvas at the top of the ones under a point, of this one and what it has. The canvases are drawn from the bottom to the
    top, a parent before its children : they are looked at the other way, and it ends with the first two.

    It's between two frames : everything is where the last layout put it, as layerize() draws it. Like there, what clips its
    children, and what draws nothing that far (its ink), isn't gone into.
*/
bool CanvasHandler::hit(double x,
                        double y,
                        float fromLeft,
                        float fromTop,
                        bool pointer,
                        Hit *found)
{
    float width, height, left, top;

    if (!this->isDrawn()
        || !this->getDimensions(&width, &height, &left, &top)) {
        return false;
    }

    const bool inWindow = m_CoordPosition == COORD_ABSOLUTE;
    const float ownLeft = left + (inWindow ? 0 : fromLeft),
                ownTop  = top + (inWindow ? 0 : fromTop);

    if (this->isTransformed()) {
        SkMatrix back;

        if (!this->transformMatrix(ownLeft, ownTop, width, height)
                 .invert(&back)) {
            return false;
        }

        const SkPoint point
            = back.mapPoint({ static_cast<float>(x), static_cast<float>(y) });

        x = point.x();
        y = point.y();
    }

    const Rect box    = { .m_fLeft   = ownLeft,
                          .m_fTop    = ownTop,
                          .m_fRight  = ownLeft + width,
                          .m_fBottom = ownTop + height };
    const bool inside = box.contains(x, y);
    const bool sameInk
        = m_InkKnown && m_Zoom == 1.0 && !YGNodeGetHasNewLayout(m_YogaRef);

    if (!inside
        && (!m_Overflow
            || (sameInk && !inWindow
                && (x < ownLeft - m_InkLeft - 1
                    || x > ownLeft + width + m_InkRight + 1
                    || y < ownTop - m_InkTop - 1
                    || y > ownTop + height + m_InkBottom + 1)))) {
        return false;
    }

    if (m_PointerEvents != kPointerEvents_Inherit && !found->any) {
        pointer = m_PointerEvents == kPointerEvents_Auto;
    }

    const float childrenLeft = left + fromLeft, childrenTop = top + fromTop;
    const float scrollLeft = this->shownScroll(false),
                scrollTop  = this->shownScroll(true);
    /* The rows of a list (findRows()) : the ones around the point, not all of them */
    const float inRows = y - (childrenTop - scrollTop);
    const float reach  = m_RowsReach + 2;
    bool rows          = sameInk && m_RowsFrom;

    for (CanvasHandler *cur = m_Last; cur; cur = cur->m_Prev) {
        if (rows && cur->m_Next == m_RowsEnd) {
            /* The last row : from the first one that starts after the point */
            rows = false;

            CanvasHandler *row = m_RowsFrom;

            while (row->m_Next != m_RowsEnd
                   && YGNodeLayoutGetTop(row->m_YogaRef) <= inRows + reach) {
                row = row->m_Next;
            }

            for (; row; row = row->m_Prev) {
                const float rowTop = YGNodeLayoutGetTop(row->m_YogaRef);

                if (rowTop + YGNodeLayoutGetHeight(row->m_YogaRef)
                    < inRows - reach) {
                    break;
                }

                if (rowTop <= inRows + reach
                    && row->hit(x, y, childrenLeft - scrollLeft,
                                childrenTop - scrollTop, pointer, found)) {
                    return true;
                }
            }

            break;
        }

        const bool scrolls = cur->m_CoordPosition != COORD_FIXED;

        if (cur->hit(x, y, childrenLeft - (scrolls ? scrollLeft : 0),
                     childrenTop - (scrolls ? scrollTop : 0), pointer, found)) {
            return true;
        }
    }

    /* (the canvas of the window is only what the others are in) */
    if (!inside || !pointer || (!m_Parent && !found->any)) {
        return false;
    }

    if (found->top) {
        found->under = this;

        return true;
    }

    found->top = this;

    return found->any;
}

void CanvasHandler::onDrag(InputEvent *ev, CanvasHandler *target, bool end)
{
    Args arg;
    int64_t layerX, layerY;

    this->layerPoint(ev, &layerX, &layerY);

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
    arg[5].set(layerX);
    arg[6].set(layerY);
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
    int64_t layerX, layerY;

    this->layerPoint(ev, &layerX, &layerY);

    arg[0].set(InputEvent::kMouseDrop_Type);
    arg[1].set(ev->m_x);
    arg[2].set(ev->m_y);
    arg[3].set((int64_t)0);
    arg[4].set((int64_t)0);
    arg[5].set(layerX);
    arg[6].set(layerY);
    arg[7].set(drop);
    arg[8].set(ev->m_Modifiers);

    this->fireEvent<CanvasHandler>(CanvasHandler::MOUSE_EVENT, arg);
}

void CanvasHandler::checkDrop(InputEvent *ev,
                              Graphics::CanvasHandler *drag)
{
    if (!drag || !(drag->m_Flags & kDrag_Flag)) return;

    CanvasHandler *underneath = ev->m_Under ? ev->m_Under : this;

    CanvasHandler *target = (drag == this) ? underneath : this;

    drag->onDrag(ev, target, true);
    target->onDrop(ev, drag);

    drag->m_Flags &= ~kDrag_Flag;
}

void CanvasHandler::checkDrag(InputEvent *ev,
                              Graphics::CanvasHandler *drag)
{
    if (!drag) return;

    CanvasHandler *underneath = ev->m_Under ? ev->m_Under : this;

    drag->onDrag(ev, (this == drag) ? underneath : this);
}

void CanvasHandler::onInputEvent(InputEvent *ev)
{
    InputHandler *inputHandler = m_NidiumContext->getInputHandler();

    switch (ev->getType()) {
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

/*
    A scroll of the wheel or of the trackpad, on the canvas under the mouse
    (|this|). What it scrolls is the closest canvas that can move that way: one
    that is at its end lets the one around it scroll, as the scroll views of
    the system do. A gesture keeps what it started with until it ends, its
    momentum included, wherever the mouse goes meanwhile.
*/
void CanvasHandler::handleScroll(InputEvent *ev)
{
    /* Context::triggerEvents() did it : the canvas its gesture started on */
    if (ev->m_data[5] /* consumed */) {
        return;
    }

    InputHandler *inputHandler = m_NidiumContext->getInputHandler();
    bool gesture               = (ev->m_data[6] & InputEvent::kScrollFlag_Gesture) != 0;
    CanvasHandler *target      = nullptr;
    CanvasHandler *bounces     = nullptr;

    if (gesture && ev->m_data[4] != InputEvent::kScrollState_start) {
        target = inputHandler->getCurrentScrollHandler();
    }

    if (!target) {
        for (CanvasHandler *handler = this; handler != NULL; handler = handler->getParent()) {
            if (handler->m_KeepsScroll) {
                break;
            }

            /* (what still comes back is caught by the fingers) */
            if (handler->canScrollBy(ev->m_ScrollX, ev->m_ScrollY) || (gesture && handler->m_Bounce)) {
                target = handler;
                break;
            }

            const bool vertical = fabs(ev->m_ScrollY) >= fabs(ev->m_ScrollX);

            if (gesture && !bounces && handler->bounces(vertical)) {
                bounces = handler;
            }

            if (handler->m_Overscroll[vertical] != kOverscroll_Auto
                && (vertical ? handler->m_ScrollableY : handler->m_ScrollableX) && handler->getScrollRange(vertical) > 0) {
                /* Nothing around it scrolls instead */
                break;
            }
        }

        if (!target) {
            /* All of them are at their end : the closest one goes past it */
            target = bounces;
        }

        inputHandler->setCurrentScrollHandler(target);

        if (gesture) {
            m_NidiumContext->letGo(target);
            inputHandler->scrollGestureStarted();
        }
    }

    if (target) {
        target->scrollFromEvent(ev);
    }
}

/*
    Called by Context whenever there are pending events on this canvas
    Currently only handle mouse & scroll events.
*/
void CanvasHandler::handleEvent(InputEvent *ev)
{
    InputHandler *inputHandler = m_NidiumContext->getInputHandler();

    if (ev->getType() == InputEvent::kScroll_type) {
        this->handleScroll(ev);
        this->onInputEvent(ev);

        return;
    }

    int64_t layerX, layerY;

    this->layerPoint(ev, &layerX, &layerY);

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

                arg[5].set(layerX);
                arg[6].set(layerY);
                arg[7].set(this);              // target
                arg[8].set(ev->m_Modifiers);

                if (ev->getType() == InputEvent::kMouseClick_Type
                        && ev->m_data[0] == 1
                        && inputHandler->getCurrentScrollHandler() == handler) {
                    inputHandler->setCurrentScrollHandler(nullptr);
                }
                break;
            default:
                break;
        }

        EventState evState;
        handler->fireEventSync<CanvasHandler>(MOUSE_EVENT, arg, &evState);

        if (evState.stopped) {
            // stopPropagation() has been called on the event
            break;
        }
    }

    this->onInputEvent(ev);
}

} // namespace Graphics
} // namespace Nidium
