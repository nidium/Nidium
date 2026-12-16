/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsvm_h__
#define binding_jsvm_h__

#include <string>

#include "Binding/ClassMapper.h"

namespace Nidium {
namespace Binding {

class JSVM : public ClassMapper<JSVM>
{
public:
    JSVM();

    static void RegisterObject(v8::Isolate *cx);
    static v8::Local<v8::Object> RegisterModule(v8::Isolate *cx);

    static JSFunctionSpec *ListStaticMethods();

protected:
    NIDIUM_DECL_JSCALL_STATIC(run);

private:
    struct Options
    {
        v8::Local<v8::Object> sandbox;
        v8::Local<v8::Object> scope;
        v8::Local<v8::String> filename;
        int32_t lineOffset = 1;
    };

    static bool ParseOptions(v8::Isolate *cx,
                             v8::Local<v8::Value> optionsValue,
                             Options *options);

    static bool GetRunData(v8::Isolate *cx, v8::Local<v8::Value> arg, std::string *data);
};

/*
    Global object used to run some code with the "sandbox" option : a context
    of its own, whose global variables are the properties of the object given
    by the user (read, written, declared and deleted there). What the object
    doesn't have is looked for in the global object of this context, which
    only has the standard classes.
*/
class JSVMSandbox
{
public:
    static v8::Local<v8::Context>
    CreateContext(v8::Isolate *cx, v8::Local<v8::Object> userObject);
};

} // namespace Binding
} // namespace Nidium

#endif
