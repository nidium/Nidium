/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSNML.h"
#include "Frontend/NML.h"


namespace Nidium {
namespace Binding {

bool JSNML::JSStatic_parse(v8::Isolate *cx, JSCallArgs &args)
{
    if (!args[0]->IsString()) {
        JSUtils::ReportError(cx, "parse() first argument must be a string");
        return false;
    }

    JSAutoByteString str;

    str.encodeUtf8(cx, args[0].As<v8::String>());

    v8::Local<v8::Object> tree = Frontend::NML::BuildLST(cx, str.ptr());

    // NML::BuildLST() may throw an exception is case of multiple
    // properties defined with the same name.
    if (JSUtils::IsExceptionPending(cx)) {
        return false;
    }

    args.rval().setObjectOrNull(tree);

    return true;
}

JSFunctionSpec *JSNML::ListStaticMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN_STATIC(JSNML, parse, 1),
        JS_FS_END
    };

    return funcs;
}


void JSNML::RegisterObject(v8::Isolate *cx)
{
    JSNML::ExposeClass<0>(cx, "NML");
}


} // namespace Binding
} // namespace Nidium
