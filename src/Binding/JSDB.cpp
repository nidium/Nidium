/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSDB.h"
#include "Binding/JSModuleLoader.h"

#include <leveldb/db.h>
#include "Binding/JSApi.h"

#include "Core/Path.h"
#include "Binding/NidiumJS.h"

namespace Nidium {
namespace Binding {

// {{{ JSDB Bindings
JSDB *JSDB::Constructor(JSContext *cx, JS::CallArgs &args,
    JS::HandleObject obj)
{

    if (!args[0].isString()) {
        JS_ReportErrorUTF8(cx, "First argument must be a string");
        return nullptr;
    }

    JS::RootedString jsPath(cx, args[0].toString());
    JSAutoByteString dbPath(cx, jsPath);
    Core::Path path(dbPath.ptr());
    if (!path.path()) {
        JS_ReportErrorUTF8(cx, "Invalid DB path");
        return nullptr;
    }

    JSDB *jsdb = new JSDB(path.path());
    if (!jsdb->ok()) {
        JS_ReportErrorUTF8(cx, "Failed to create DB");

        delete jsdb;

        return nullptr;
    }

    return jsdb;
}

bool JSDB::JS_set(JSContext *cx, JS::CallArgs &args)
{
    if (!args[0].isString()) {
        JS_ReportErrorUTF8(cx, "set() : key must be a string");
        return false;
    }

    JSAutoByteString key(cx, args[0].toString());
    if (!this->set(cx, key.ptr(), args[1])) {
        JS_ReportErrorUTF8(cx, "Failed to set data");
        return false;
    }

    return true;
}

bool JSDB::JS_get(JSContext *cx, JS::CallArgs &args)
{
    if (!args[0].isString()) {
        JS_ReportErrorUTF8(cx, "get() : key must be a string");
        return false;
    }

    JSAutoByteString key(cx, args[0].toString());
    JS::RootedValue rval(cx);

    if (!this->get(cx, key.ptr(), &rval)) {
        JS_ReportErrorUTF8(cx, "Failed to retreive data");
        return false;
    }

    args.rval().set(rval);

    return true;
}

bool JSDB::JS_delete(JSContext *cx, JS::CallArgs &args)
{
    if (!args[0].isString()) {
        JS_ReportErrorUTF8(cx, "delete() : key must be a string");
        return false;
    }

    JSAutoByteString key(cx, args[0].toString());
    JS::RootedValue rval(cx);

    if (!this->del(key.ptr())) {
        JS_ReportErrorUTF8(cx, "Failed to delete data");
        return false;
    }

    return true;
}

bool JSDB::JS_drop(JSContext *cx, JS::CallArgs &args)
{
    if (!this->drop()) {
        JS_ReportErrorUTF8(cx, "Failed to drop DB");
        return false;
    }

    return true;
}

bool JSDB::JS_close(JSContext *cx, JS::CallArgs &args)
{
    if (!this->close()) {
        JS_ReportErrorUTF8(cx, "Failed to drop DB");
        return false;
    }

    return true;
}


// }}}

// {{{ JSDB Implementation
JSDB::JSDB(const char *path)
    : DB(path)
{
}

bool JSDB::set(JSContext *cx, const char *key, JS::HandleValue val)
{
    uint64_t *data;
    size_t data_len;
    bool success;

    if (!JSUtils::WriteStructuredClone(cx, val, &data, &data_len)) {
        return false;
    }

    success = DB::set(key, reinterpret_cast<uint8_t *>(data), data_len);

    free(data);

    return success;
}

bool JSDB::get(JSContext *cx, const char *key, JS::MutableHandleValue rval)
{
    std::string data;

    if (m_Database == nullptr) {
        rval.setUndefined();
        return false;
    }

    if (!DB::get(key, data)) {
        rval.setUndefined();
        return true;
    }

    if (!JSUtils::ReadStructuredClone(cx, data.data(), data.length(), rval)) {
        JS_ClearPendingException(cx);
        JS_ReportErrorUTF8(cx, "Unable to read internal data");
        return false;
    }

    return true;
}
// }}}

JSFunctionSpec *JSDB::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSDB, get, 1),
        CLASSMAPPER_FN(JSDB, set, 2),
        CLASSMAPPER_FN(JSDB, delete, 1),
        CLASSMAPPER_FN(JSDB, close, 0),
        CLASSMAPPER_FN(JSDB, drop, 0),
        JS_FS_END
    };

    return funcs;
}


static JSObject *registerCallback(JSContext *cx)
{
    JS::RootedObject obj(cx, JS_NewPlainObject(cx));

    JSDB::ExposeClass<1>(cx, "DB", 0, JSDB::kEmpty_ExposeFlag, obj);

    JS::RootedValue val(cx);
    if (!JS_GetProperty(cx, obj, "DB", &val)) {
        return nullptr;
    }

    JS::RootedObject ret(cx, val.toObjectOrNull());

    return ret;
}

void JSDB::RegisterObject(JSContext *cx)
{
    JSModuleLoader::RegisterNative("DB", registerCallback);
}


} // namespace Binding
} // namespace Nidium
