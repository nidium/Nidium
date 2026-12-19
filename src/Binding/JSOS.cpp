/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "JSOS.h"

#include "JSUtils.h"
#include "Binding/JSModuleLoader.h"
#ifdef NIDIUM_PRODUCT_FRONTEND
#include "Interface/SystemInterface.h"
#endif

namespace Nidium {
namespace Binding {


void JSOS::RegisterObject(v8::Isolate *cx)
{
    JSModuleLoader::RegisterNative("OS", JSOS::RegisterModule);
}

v8::Local<v8::Object> JSOS::RegisterModule(v8::Isolate *cx)
{
    v8::Local<v8::Object> exports = JSOS::ExposeObject(cx, "OS");

    // Platform
    v8::Local<v8::String> platformStr = JSUtils::NewStringWithEncoding(cx,
                                      NIDIUM_PLATFORM, strlen(NIDIUM_PLATFORM), "utf8");
    v8::Local<v8::Value> platform = v8::Local<v8::Value>(platformStr);

    JSUtils::DefineProperty(cx, exports, "platform", platform,
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE);

    // Language
#ifdef NIDIUM_PRODUCT_FRONTEND
    Interface::SystemInterface* interface = Interface::SystemInterface::GetInstance();
    const char *clang = interface->getLanguage();
    v8::Local<v8::String> langStr = JSUtils::NewStringWithEncoding(cx,
                                      clang, strlen(clang), "utf8");
    v8::Local<v8::Value> lang = v8::Local<v8::Value>(langStr);

    JSUtils::DefineProperty(cx, exports, "language", lang,
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE);
#endif

    return exports;
}

} // namespace Binding
} // namespace Nidium

