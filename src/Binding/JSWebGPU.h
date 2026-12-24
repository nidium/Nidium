/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jswebgpu_h__
#define binding_jswebgpu_h__

#include "Binding/JSApi.h"

namespace Nidium {
namespace Binding {

/*
    WebGPU, on Dawn. Most of it is generated at build time from the IDL of the
    specification and the description Dawn has of its API (tools/webgpu) :
    JSWebGPU.cpp has the rest, and tells how the two fit.
*/
class JSWebGPU
{
public:
    /*
        The classes (GPUDevice, GPUBuffer...), the constants (GPUBufferUsage...)
        and the entry point, |__nidium__.gpu| : what |navigator.gpu| is in a
        standard application. Main context only, once its window exists.
    */
    static bool RegisterObject(v8::Isolate *cx);

    /* Before the isolate ends : what Dawn has not answered yet isn't for it anymore */
    static void Shutdown();
};

} // namespace Binding
} // namespace Nidium

#endif
