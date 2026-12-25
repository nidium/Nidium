/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_glcontext_h__
#define graphics_glcontext_h__

#include "include/core/SkRefCnt.h"

#include "Graphics/GLHeader.h"
#include "Interface/UIInterface.h"

#include "Frontend/Context.h"

struct GrGLInterface;

namespace Nidium {
namespace Interface {
extern UIInterface *__NidiumUI;
}
namespace Graphics {

// {{{ Macro's
/*
    Make the context pointed by IFACE current and make a GL call
    e.g. NIDIUM_GL_CALL(this->context, Clear(0, 0, 0, 0));
*/

#define NIDIUM_GL_MAIN_IFACE                           \
    (Nidium::Interface::__NidiumUI->getNidiumContext() \
         ->getGLState()                                \
         ->getNidiumGLContext())

#ifndef NIDIUM_ENABLE_GL_ERROR
#define NIDIUM_GL_CHECK_ERROR(X)
#else
#define NIDIUM_GL_CHECK_ERROR(X)                                         \
    do {                                                                 \
        uint32_t __err = glGetError();                                   \
        if (__err != GL_NO_ERROR) {                                      \
            ndm_logf(NDM_LOG_ERROR, "GLError",                           \
                     "gl%s() returned %d", #X, __err);                   \
        }                                                                \
    } while (false)
#endif

#ifdef NIDIUM_NO_OPENGL
/*
    No OpenGL at all with Metal nor on Windows : nothing has a context of it, these
    calls are never reached. The program of a canvas is run by ANGLE (ShaderLayer).
*/
#define NIDIUM_GL_CALL(IFACE, X)                                           \
    do {                                                                   \
        ndm_logf(NDM_LOG_ERROR, "GLContext", "gl%s() without OpenGL", #X); \
    } while (false)

#define NIDIUM_GL_CALL_RET(IFACE, X, RET)                                  \
    do {                                                                   \
        ndm_logf(NDM_LOG_ERROR, "GLContext", "gl%s() without OpenGL", #X); \
        (RET) = {};                                                        \
    } while (false)
#else
#define NIDIUM_GL_CALL(IFACE, X)     \
    do {                             \
        (IFACE)->makeCurrent();      \
        gl##X;                       \
        NIDIUM_GL_CHECK_ERROR(X);    \
    } while (false)

#define NIDIUM_GL_CALL_RET(IFACE, X, RET) \
    do {                                  \
        (IFACE)->makeCurrent();           \
        (RET) = gl##X;                    \
        NIDIUM_GL_CHECK_ERROR(X);         \
    } while (false)
#endif

#define NIDIUM_GL_CALL_MAIN(X) NIDIUM_GL_CALL((NIDIUM_GL_MAIN_IFACE), X)

#define NIDIUM_GL_CALL_RET_MAIN(X, RET) \
    NIDIUM_GL_CALL_RET(NIDIUM_GL_MAIN_IFACE, X, RET)

// }}}

// {{{ GLContext
class GLContext
{
public:
    /*
        Wrap |wrappedCtx| or, if NULL, create a new context that shares its
        resources with the main one
    */
    GLContext(Interface::UIInterface *ui,
              Interface::NativeGLContext wrappedCtx = NULL,
              bool webgl                            = false);
    ~GLContext();

    inline Interface::NativeGLContext getGLContext() const
    {
        return m_NativeGLCtx;
    }

    /*
        OpenGL functions to be used by Skia. Created on first use.
        The GLContext must outlive it
    */
    sk_sp<const GrGLInterface> iface();

    inline bool makeCurrent()
    {
        return m_UI->makeGLCurrent(m_NativeGLCtx);
    }

    Interface::UIInterface *getUI() const
    {
        return m_UI;
    }

private:
    void createInterface();

    Interface::NativeGLContext m_NativeGLCtx;
    Interface::UIInterface *m_UI;
    bool m_Wrapped;
    sk_sp<const GrGLInterface> m_NativeInterface;
    sk_sp<const GrGLInterface> m_Interface;
};
// }}}

} // namespace Graphics
} // namespace Nidium

#endif
