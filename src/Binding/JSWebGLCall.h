/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jswebglcall_h__
#define binding_jswebglcall_h__

/*
    How the binding of WebGL calls OpenGL : the GL_Xxx() functions of ANGLE,
    after the context was made current (WebGLContext::useANGLE(), which also
    notes that the canvas may show something else). The current context of
    ANGLE has nothing to do with the one of the OpenGL of the system.
*/

#include <angle_entry_points.h>

/* The functions of its extensions that WebGL calls (generated, see tools/webgl) */
#include "Binding/JSWebGLEntryPoints.h"

#define GL_CALL(IFACE, FN)         \
    do {                           \
        if ((IFACE)->useANGLE()) { \
            GL_##FN;               \
        }                          \
    } while (false)

#define GL_CALL_RET(IFACE, FN, RET) \
    do {                            \
        if ((IFACE)->useANGLE()) {  \
            (RET) = GL_##FN;        \
        }                           \
    } while (false)

#endif
