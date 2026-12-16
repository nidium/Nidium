/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSDebug.h"
#include "Binding/NidiumJS.h"

#include <string.h>

#include <string>

namespace Nidium {
namespace Binding {


//  {{{ Implementation
bool JSDebug::JS_serialize(v8::Isolate *cx, JSCallArgs &args)
{
    uint64_t *data;
    size_t data_len;

    if (!JSUtils::WriteStructuredClone(cx, args[0], &data, &data_len,
                                       NidiumJS::GetObject(cx))) {
        return false;
    }

    v8::Local<v8::Object> arraybuffer = JSUtils::NewArrayBufferWithCopiedContents(cx, data_len, data);

    free(data);

    if (arraybuffer.IsEmpty()) {
        return false;
    }

    args.rval().setObjectOrNull(arraybuffer);

    return true;
}

bool JSDebug::JS_unserialize(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Object> objdata;
    uint32_t offset = 0;

    if (!ConvertArgs(cx, args, 1, &objdata, &offset)) {
        return false;
    }

    if (objdata.IsEmpty() || !objdata->IsArrayBuffer()) {
        JSUtils::ReportError(cx, "unserialize() invalid data (not an ArrayBuffer)");
        return false;
    }
    uint32_t len  = objdata.As<v8::ArrayBuffer>()->ByteLength();
    

    v8::Local<v8::Value> inval;

    if (offset >= len) {
        JSUtils::ReportError(cx, "unserialize() offset overflow");
        return false;
    }

    // The buffer could be moved by the GC while it's read
    std::string data;
    {
        uint8_t *ptr = JSUtils::BufferData(objdata);
        data.assign(reinterpret_cast<char *>(ptr) + offset, len - offset);
    }

    bool read;
    {
        JSAutoCatch tc(cx);
        read = JSUtils::ReadStructuredClone(cx, data.data(), data.length(),
                                            &inval, NidiumJS::GetObject(cx));
    }

    if (!read) {
        JSUtils::ReportError(cx, "unserialize() invalid data");
        return false;
    }

    args.rval().set(inval);

    return true;
}


// }}}

JSFunctionSpec *JSDebug::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSDebug, serialize, 1),
        CLASSMAPPER_FN(JSDebug, unserialize, 1),
        JS_FS_END
    };

    return funcs;
}

// {{{ Registration
void JSDebug::RegisterObject(v8::Isolate *cx)
{
    JSDebug::ExposeClass(cx, "NidiumDebug");
    JSDebug::CreateUniqueInstance(cx, new JSDebug(), "Debug");
}
// }}}

} // namespace Binding
} // namespace Nidium
