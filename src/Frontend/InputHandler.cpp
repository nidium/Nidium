#include "Frontend/InputHandler.h"
#include "Graphics/Geometry.h"

namespace Nidium {
namespace Frontend {

void InputHandler::clear()
{
    m_InputEvents->clear();

    /*
        Switch pending events & processed events
    */
    std::vector<InputEvent> *tmp = m_InputEvents;
    m_InputEvents = m_PendingInputEvents;
    m_PendingInputEvents = tmp;
}

void InputHandler::forget(const Graphics::CanvasHandler *handler)
{
    for (InputEvent &ev : *m_InputEvents) {
        if (ev.m_Handler == handler) {
            ev.m_Handler = nullptr;
        }

        if (ev.m_Under == handler) {
            ev.m_Under = nullptr;
        }
    }

    if (m_CurrentClickedHandler == handler) {
        m_CurrentClickedHandler = nullptr;
    }

    /* A gesture that scrolled it goes on without it */
    if (m_CurrentScrollHandler == handler) {
        m_CurrentScrollHandler = nullptr;
    }
}

} // namespace Frontend
} // namespace Nidium
