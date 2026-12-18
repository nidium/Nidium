/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/GLContext.h"

#include <stdlib.h>
#include <string.h>

#include "Core/Utils.h"

#include "include/gpu/ganesh/gl/GrGLInterface.h"
#ifdef __linux__
#include <SDL3/SDL.h>
#include "include/gpu/ganesh/gl/GrGLAssembleInterface.h"
#endif

using Nidium::Interface::UIInterface;

namespace Nidium {
namespace Graphics {

GLContext::GLContext(UIInterface *ui, SDL_GLContext wrappedCtx, bool webgl)
    : m_SDLGLCtx(wrappedCtx), m_UI(ui), m_Wrapped(wrappedCtx != NULL)
{
    if (m_Wrapped) {
        return;
    }

    SDL_GLContext oldctx = m_UI->getCurrentGLContext();

    /* The new context share with the "main" GL context */
    if (!m_UI->makeMainGLCurrent()) {
        ndm_log(NDM_LOG_ERROR, "GLContext", "Can't make main current");
    }

    m_SDLGLCtx = m_UI->createSharedContext(webgl);
    if (m_SDLGLCtx == NULL) {
        ndm_log(NDM_LOG_ERROR, "GLContext", "Can't create context");
    }

    /* Restore to the old GL Context */
    if (!m_UI->makeGLCurrent(oldctx)) {
        ndm_log(NDM_LOG_ERROR, "GLContext", "Can't restore old ctx");
    }
}

GLContext::~GLContext()
{
    if (!m_Wrapped) {
        m_UI->makeMainGLCurrent();
        /*
            TODO: LEAK :
            Whenever we try to delete a GL ctx, the screen become black.
        */
        // m_UI->deleteGLContext(m_SDLGLCtx);
    }
}

sk_sp<const GrGLInterface> GLContext::iface()
{
    if (!m_Interface) {
        this->createInterface();
    }

    return m_Interface;
}

/*
    Skia assumes that its GL context is always the current one, but it makes GL calls
    from a lot of places (drawing, resources freed by the GC, ...) while WebGL canvas
    have their own context. Hence give to Skia functions that first make |this| current.
*/
void GLContext::createInterface()
{
    this->makeCurrent();

#ifdef __linux__
    /*
        The functions SDL finds for the context it made : GLX with X11 and
        EGL with Wayland, where the native interface of Skia is only built
        for one of them.

        Skia also asks for eglQueryString(), to read the extensions of EGL
        when it gets one. GLX (through libglvnd) never says that it doesn't
        know a name : it makes a function for it, which does nothing and
        returns what the register had. On x86_64 that was a pointer Skia
        then read (a crash when the first context is made); on arm64 it was
        the display given, null. The functions of EGL are only the ones of a
        context of EGL.
    */
    m_NativeInterface = GrGLMakeAssembledInterface(
        nullptr, [](void *, const char name[]) -> GrGLFuncPtr {
            if (strncmp(name, "egl", 3) == 0 && !SDL_EGL_GetCurrentDisplay()) {
                return nullptr;
            }
            return SDL_GL_GetProcAddress(name);
        });
#else
    m_NativeInterface = GrGLMakeNativeInterface();
#endif

    if (!m_NativeInterface) {
        ndm_log(NDM_LOG_ERROR, "GLContext",
                "Fatal OpenGL Error: Failed to create GrGL Interface...exiting");
        Core::Utils::Exit(1);
    }

    sk_sp<GrGLInterface> wrapper = sk_make_sp<GrGLInterface>();

    wrapper->fStandard   = m_NativeInterface->fStandard;
    wrapper->fExtensions = m_NativeInterface->fExtensions;

#define NIDIUM_GL_FUNCTION(NAME)                                                 \
    if (m_NativeInterface->fFunctions.f##NAME) {                                 \
        wrapper->fFunctions.f##NAME                                              \
            = [this, fn = &m_NativeInterface->fFunctions.f##NAME](auto... args) { \
                  this->makeCurrent();                                           \
                  return (*fn)(args...);                                         \
              };                                                                 \
    }
#include "Graphics/GLInterfaceFunctions.inc"
#undef NIDIUM_GL_FUNCTION

#define NIDIUM_GL_FUNCTION(NAME) +1
    static_assert(sizeof(GrGLInterface::Functions)
                      == sizeof(GrGLFunction<GrGLFinishFn>) * (0
#include "Graphics/GLInterfaceFunctions.inc"
                                                              ),
                  "GLInterfaceFunctions.inc doesn't match the functions used by skia");
#undef NIDIUM_GL_FUNCTION

    m_Interface = wrapper;
}

} // namespace Graphics
} // namespace Nidium
