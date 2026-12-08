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

    static void RegisterObject(JSContext *cx);
    static JSObject *RegisterModule(JSContext *cx);

    static JSFunctionSpec *ListStaticMethods();

protected:
    NIDIUM_DECL_JSCALL_STATIC(run);

private:
    struct Options
    {
        Options(JSContext *cx)
            : sandbox(cx), scope(cx), filename(cx), lineOffset(1), debugger(false)
        {
        }

        JS::RootedObject sandbox;
        JS::RootedObject scope;
        JS::RootedString filename;
        int32_t lineOffset;
        bool debugger;
    };

    static bool ParseOptions(JSContext *cx,
                             JS::HandleValue optionsValue,
                             Options *options);

    static bool GetRunData(JSContext *cx, JS::HandleValue arg, std::string *data);
};

/*
    Global object used to run some code with the "sandbox" option. The variables
    created on this global are also set on the object given by the user.
*/
class JSVMSandbox
{
public:
    static JSObject *
    CreateGlobal(JSContext *cx, JS::HandleObject userObject, bool debugger);

private:
    // Slot of the global, holds the (wrapped) object of the user
    static const uint32_t kUserObjectSlot = 0;

    static bool AddProperty(JSContext *cx,
                            JS::HandleObject global,
                            JS::HandleId id,
                            JS::HandleValue val);
    static const JSClass *GetJSClass();
};

} // namespace Binding
} // namespace Nidium

#endif
