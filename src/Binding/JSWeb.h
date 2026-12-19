/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsweb_h__
#define binding_jsweb_h__

#include "Binding/JSApi.h"

namespace Nidium {
namespace Binding {

/*
    Classes of the web that every context has, frontend or server : URL,
    URLSearchParams, TextEncoder, TextDecoder. What needs to be native is
    (the parser of URLs, the UTF-8 codec), the classes themselves are the
    JS of JSWebScript.h, evaluated when the global object is created.
*/
class JSWeb
{
public:
    static bool RegisterObject(v8::Isolate *cx, v8::Local<v8::Object> global);
};

} // namespace Binding
} // namespace Nidium

#endif
