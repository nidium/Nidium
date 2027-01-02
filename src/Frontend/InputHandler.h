/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef frontend_inputhandler_h__
#define frontend_inputhandler_h__

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <deque>
#include <utility>

#include "Graphics/Geometry.h"


namespace Nidium {
namespace Graphics {
    class CanvasHandler;
}
}

namespace Nidium {
namespace Frontend {

static const char *InputEvent_Names[]
    = { "mousemove", "mousedown", "mouseup", "dblclick", "dragstart",
        "dragend",   "dragover",  "drop",    "drag",     "mousewheel",
        "scroll",
        "back", "volumeup", "volumedown", "compositionstart",
        "compositionupdate", "compositionend",
        "keyup", "keydown" };

class InputEvent
{
public:
    enum Type
    {
        kMouseMove_Type = 0,
        kMouseClick_Type,
        kMouseClickRelease_Type,
        kMouseDoubleClick_Type,
        kMouseDragStart_Type,
        kMouseDragEnd_Type,
        kMouseDragOver_Type,
        kMouseDrop_Type,
        kMouseDrag_Type,
        kMouseWheel_Type,
        kScroll_type,
        kHardwareKey_back,
        kHardwareKey_volumeUp,
        kHardwareKey_volumeDown,
        kCompositionStart_type,
        kCompositionUpdate_type,
        kCompositionEnd_type,
        kKeyUp_type,
        kKeyDown_type
    };

    enum ScrollState
    {
        kScrollState_start = 0,
        kScrollState_move,
        kScrollState_end
    };

    /*
        What a scroll event (kScroll_type) is, in m_data[6]. A gesture
        (trackpad, Magic Mouse) starts, moves and ends, and what the system
        adds once the fingers left (its momentum) is a part of it: all of it
        scrolls the canvas the gesture started on. A notch of a wheel is an
        event of its own.
    */
    enum ScrollFlags
    {
        kScrollFlag_Gesture  = 1 << 0,
        kScrollFlag_Momentum = 1 << 1
    };

    enum KeyModifier
    {
        kKeyModifier_Shift   = 1 << 0,
        kKeyModifier_Alt     = 1 << 1,
        kKeyModifier_Control = 1 << 2,
        kKeyModifier_Meta    = 1 << 3
    };

    InputEvent(Type type,
               int ix,
               int iy,
               uint32_t *idata   = NULL,
               uint8_t idata_len = 0)
        : m_x(ix), m_y(iy), m_Type(type)
    {
        memset(m_data, 0, sizeof(m_data));

        if (idata && idata_len <= 8) {
            memcpy(m_data, idata, sizeof(uint32_t) * idata_len);
        }
    }

    bool isInRect(Graphics::Rect rect)
    {
        return rect.contains(m_x, m_y);
    }

    Type getType() const
    {
        return m_Type;
    }

    /*
        One name per type : GetName() indexes the table by the type, and the two
        of the keys had none until 2026-12-31 (a read past the end, had anything
        made such an event)
    */
    static_assert(sizeof(InputEvent_Names) / sizeof(*InputEvent_Names)
                      == kKeyDown_type + 1,
                  "InputEvent_Names and InputEvent::Type drifted apart");

    static const char *GetName(int type)
    {
        return InputEvent_Names[type];
    }

    void setData(int index, uint32_t data)
    {
        m_data[index] = data;
    }

    int m_x, m_y;
    int m_data[8];
    /*
        How far a scroll event scrolls, in points, as the system says it (its
        acceleration and its momentum are in these numbers): not whole numbers
    */
    double m_ScrollX = 0, m_ScrollY = 0;
    /* The modifier keys held (KeyModifiers) when a mouse event came */
    int m_Modifiers = 0;
    /* The canvas at the top where it happened, and the one just under it : null for none */
    Graphics::CanvasHandler *m_Handler = nullptr;
    Graphics::CanvasHandler *m_Under   = nullptr;

private:
    Type m_Type;
};

class InputHandler
{
public:
    void pushEvent(InputEvent &ev)
    {
        m_InputEvents.push_back(std::move(ev));
    }

    void clear();

    /* A canvas is deleted : no event is for it anymore */
    void forget(const Graphics::CanvasHandler *handler);

    size_t count() const
    {
        return m_InputEvents.size();
    }

    /*
        The oldest event, which isn't in the list anymore : what handles it can run another frame, which takes the ones that
        follow. It's known from here until it goes : forget() clears the canvases it has.
    */
    class Taken
    {
    public:
        explicit Taken(InputHandler *from)
            : event(std::move(from->m_InputEvents.front())), m_From(from),
              m_Outer(from->m_Taken)
        {
            from->m_InputEvents.pop_front();
            from->m_Taken = this;
        }

        ~Taken()
        {
            m_From->m_Taken = m_Outer;
        }

        Taken(const Taken &)            = delete;
        Taken &operator=(const Taken &) = delete;

        InputEvent event;

    private:
        friend class InputHandler;

        InputHandler *m_From;
        Taken *m_Outer;
    };

    void setCurrentClickedHandler(Graphics::CanvasHandler *handler)
    {
        m_CurrentClickedHandler = handler;
    }

    Graphics::CanvasHandler *getCurrentClickedHandler() const
    {
        return m_CurrentClickedHandler;
    }

    void setCurrentScrollHandler(Graphics::CanvasHandler *handler)
    {
        this->m_CurrentScrollHandler = handler;
    }

    /*
        How many gestures were given what they scroll, or nothing : a start
        that was pushed is dispatched by the next frame, this tells when
    */
    void scrollGestureStarted()
    {
        m_ScrollGestures++;
    }

    uint64_t getScrollGestures() const
    {
        return m_ScrollGestures;
    }

    Graphics::CanvasHandler *getCurrentScrollHandler() {
        return this->m_CurrentScrollHandler;
    }

private:
    std::deque<InputEvent> m_InputEvents;
    /* The ones being handled, the last one first */
    Taken *m_Taken = nullptr;

    Graphics::CanvasHandler *m_CurrentClickedHandler = nullptr;
    Graphics::CanvasHandler *m_CurrentScrollHandler  = nullptr;
    uint64_t m_ScrollGestures                        = 0;
};

}
}

#endif
