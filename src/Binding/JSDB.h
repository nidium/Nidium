/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsdb_h__
#define binding_jsdb_h__

#include "Core/DB.h"

#include "Binding/JSApi.h"

#include "Binding/ClassMapper.h"

namespace Nidium {
namespace Binding {

class JSDB : public ClassMapper<JSDB>, public Nidium::Core::DB
{
public:
    JSDB(const char *name);
    bool set(v8::Isolate *cx, const std::string &key, v8::Local<v8::Value> val);
    bool get(v8::Isolate *cx, const std::string &key, v8::Local<v8::Value> *val);
    static void RegisterObject(v8::Isolate *cx);

    static JSDB *Constructor(v8::Isolate *cx, JSCallArgs &args,
        v8::Local<v8::Object> obj);

    static JSFunctionSpec *ListMethods();
protected:

    NIDIUM_DECL_JSCALL(get);
    NIDIUM_DECL_JSCALL(set);
    NIDIUM_DECL_JSCALL(delete);
    NIDIUM_DECL_JSCALL(keys);
    NIDIUM_DECL_JSCALL(close);
    NIDIUM_DECL_JSCALL(drop);

};

} // namespace Binding
} // namespace Nidium

#endif
