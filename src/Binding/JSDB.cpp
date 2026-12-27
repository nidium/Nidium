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
JSDB *JSDB::Constructor(v8::Isolate *cx, JSCallArgs &args,
    v8::Local<v8::Object> obj)
{

    if (!args[0]->IsString()) {
        JSUtils::ReportError(cx, "First argument must be a string");
        return nullptr;
    }

    v8::Local<v8::String> jsPath = args[0].As<v8::String>();
    JSAutoByteString dbPath(cx, jsPath);
    Core::Path path(dbPath.ptr());
    if (!path.path()) {
        JSUtils::ReportError(cx, "Invalid DB path");
        return nullptr;
    }

    JSDB *jsdb = new JSDB(path.path());
    if (!jsdb->ok()) {
        JSUtils::ReportError(cx, "Failed to create DB");

        delete jsdb;

        return nullptr;
    }

    return jsdb;
}

bool JSDB::JS_set(v8::Isolate *cx, JSCallArgs &args)
{
    if (!args[0]->IsString()) {
        JSUtils::ReportError(cx, "set() : key must be a string");
        return false;
    }

    JSAutoByteString key(cx, args[0].As<v8::String>());
    if (!this->set(cx, std::string(key.ptr(), key.length()), args[1])) {
        JSUtils::ReportError(cx, "Failed to set data");
        return false;
    }

    return true;
}

bool JSDB::JS_get(v8::Isolate *cx, JSCallArgs &args)
{
    if (!args[0]->IsString()) {
        JSUtils::ReportError(cx, "get() : key must be a string");
        return false;
    }

    JSAutoByteString key(cx, args[0].As<v8::String>());
    v8::Local<v8::Value> rval;

    if (!this->get(cx, std::string(key.ptr(), key.length()), &rval)) {
        JSUtils::ReportError(cx, "Failed to retrieve data");
        return false;
    }

    args.rval().set(rval);

    return true;
}

bool JSDB::JS_delete(v8::Isolate *cx, JSCallArgs &args)
{
    if (!args[0]->IsString()) {
        JSUtils::ReportError(cx, "delete() : key must be a string");
        return false;
    }

    JSAutoByteString key(cx, args[0].As<v8::String>());
    v8::Local<v8::Value> rval;

    if (!this->del(std::string(key.ptr(), key.length()))) {
        JSUtils::ReportError(cx, "Failed to delete data");
        return false;
    }

    return true;
}

bool JSDB::JS_keys(v8::Isolate *cx, JSCallArgs &args)
{
    std::vector<std::string> keys;

    if (!DB::keys(&keys)) {
        JSUtils::ReportError(cx, "Failed to read the keys");
        return false;
    }

    std::vector<v8::Local<v8::Value>> names;

    names.reserve(keys.size());

    for (const std::string &key : keys) {
        v8::Local<v8::String> name;

        if (!v8::String::NewFromUtf8(cx, key.data(), v8::NewStringType::kNormal, static_cast<int>(key.length())).ToLocal(&name)) {
            return false;
        }

        names.push_back(name);
    }

    args.rval().set(v8::Array::New(cx, names.data(), names.size()));

    return true;
}

bool JSDB::JS_drop(v8::Isolate *cx, JSCallArgs &args)
{
    if (!this->drop()) {
        JSUtils::ReportError(cx, "Failed to drop DB");
        return false;
    }

    return true;
}

bool JSDB::JS_close(v8::Isolate *cx, JSCallArgs &args)
{
    if (!this->close()) {
        JSUtils::ReportError(cx, "Failed to drop DB");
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

bool JSDB::set(v8::Isolate *cx, const std::string &key, v8::Local<v8::Value> val)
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

bool JSDB::get(v8::Isolate *cx, const std::string &key, v8::Local<v8::Value> *rval)
{
    std::string data;

    if (m_Database == nullptr) {
        *rval = v8::Undefined(cx);
        return false;
    }

    if (!DB::get(key, data)) {
        *rval = v8::Undefined(cx);
        return true;
    }

    bool read;
    {
        JSAutoCatch tc(cx);
        read = JSUtils::ReadStructuredClone(cx, data.data(), data.length(), rval);
    }

    if (!read) {
        JSUtils::ReportError(cx, "Unable to read internal data");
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
        CLASSMAPPER_FN(JSDB, keys, 0),
        CLASSMAPPER_FN(JSDB, close, 0),
        CLASSMAPPER_FN(JSDB, drop, 0),
        JS_FS_END
    };

    return funcs;
}


static v8::Local<v8::Object> registerCallback(v8::Isolate *cx)
{
    v8::Local<v8::Object> obj = JSUtils::NewObject(cx);

    JSDB::ExposeClass<1>(cx, "DB", 0, JSDB::kEmpty_ExposeFlag, obj);

    v8::Local<v8::Value> val;
    if (!JSUtils::GetProperty(cx, obj, "DB", &val)) {
        return {};
    }

    v8::Local<v8::Object> ret = JSUtils::ToObjectOrNull(val);

    return ret;
}

void JSDB::RegisterObject(v8::Isolate *cx)
{
    JSModuleLoader::RegisterNative("DB", registerCallback);
}


} // namespace Binding
} // namespace Nidium
