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
bool JSDebug::JS_serialize(JSContext *cx, JS::CallArgs &args)
{
    uint64_t *data;
    size_t data_len;

    if (!JSUtils::WriteStructuredClone(cx, args[0], &data, &data_len,
                                       NidiumJS::GetObject(cx))) {
        return false;
    }

    JS::RootedObject arraybuffer(
        cx, JSUtils::NewArrayBufferWithCopiedContents(cx, data_len, data));

    free(data);

    if (!arraybuffer) {
        return false;
    }

    args.rval().setObjectOrNull(arraybuffer);

    return true;
}

bool JSDebug::JS_unserialize(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedObject objdata(cx);
    uint32_t offset = 0;

    if (!JS_ConvertArguments(cx, args, "o/u", objdata.address(), &offset)) {
        return false;
    }

    if (!objdata || !JS::IsArrayBufferObject(objdata)) {
        JS_ReportErrorUTF8(cx, "unserialize() invalid data (not an ArrayBuffer)");
        return false;
    }
    uint32_t len  = JS::GetArrayBufferByteLength(objdata);
    

    JS::RootedValue inval(cx);

    if (offset >= len) {
        JS_ReportErrorUTF8(cx, "unserialize() offset overflow");
        return false;
    }

    // The buffer could be moved by the GC while it's read
    std::string data;
    {
        JS::AutoCheckCannotGC nogc;
        bool shared;
        uint8_t *ptr = JS::GetArrayBufferData(objdata, &shared, nogc);
        data.assign(reinterpret_cast<char *>(ptr) + offset, len - offset);
    }

    if (!JSUtils::ReadStructuredClone(cx, data.data(), data.length(), &inval,
                                      NidiumJS::GetObject(cx))) {
        JS_ClearPendingException(cx);
        JS_ReportErrorUTF8(cx, "unserialize() invalid data");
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
void JSDebug::RegisterObject(JSContext *cx)
{
    JSDebug::ExposeClass(cx, "NidiumDebug");
    JSDebug::CreateUniqueInstance(cx, new JSDebug(), "Debug");
}
// }}}

} // namespace Binding
} // namespace Nidium
