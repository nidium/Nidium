/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsglobal_h__
#define binding_jsglobal_h__

#include "Binding/ClassMapper.h"
#include "Binding/NidiumJS.h"
#include "Binding/JSApi.h"

namespace Nidium {
namespace Binding {

class JSGlobal : public ClassMapper<JSGlobal>
{
public:
    JSGlobal(NidiumJS *njs) : m_JS(njs) {}
    virtual ~JSGlobal(){}

    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();
    static void RegisterObject(v8::Isolate *cx, v8::Local<v8::Object> global,
        NidiumJS *njs);

    /*
        The one of the context that runs : a global object isn't an object of
        this class, the context has its native object (kEmbedderIndex).
    */
    static inline JSGlobal *GetInstance(v8::Local<v8::Object> obj,
        v8::Isolate *cx = nullptr)
    {
        if (cx == nullptr) {
            return nullptr;
        }

        v8::Local<v8::Context> context = cx->GetCurrentContext();

        if (context.IsEmpty()
            || context->GetNumberOfEmbedderDataFields() <= kEmbedderIndex) {
            return nullptr;
        }

        return static_cast<JSGlobal *>(
            context->GetAlignedPointerFromEmbedderData(cx, kEmbedderIndex,
                                                       kEmbedderTag));
    }

    static constexpr bool kInstanceOfContext = true;

    /* Where a context keeps the JSGlobal of its global object */
    static const int kEmbedderIndex = 1;
    static const v8::EmbedderDataTypeTag kEmbedderTag
        = v8::kEmbedderDataTypeTagDefault;

    /*
        Override ClassMapper<T>::GetJSClass,
        since the global class has some special flags
    */
    static JSClass *GetJSClass();

    /*
        Milliseconds since the time origin : what performance.now() returns
        and what the callbacks of requestAnimationFrame() get.
        |ns| is a time of Utils::GetTick() (now when it's 0)
    */
    static double TimeSinceOrigin(uint64_t ns = 0);

    /*
        Throws the DOMException |name| (a TypeError when the class isn't
        defined). Always returns false
    */
    static bool ThrowDOMException(v8::Isolate *cx, const char *name,
                                  const char *message);
protected:
    NIDIUM_DECL_JSCALL(load);
    NIDIUM_DECL_JSCALL(setTimeout);
    NIDIUM_DECL_JSCALL(setImmediate);
    NIDIUM_DECL_JSCALL(setInterval);
    NIDIUM_DECL_JSCALL(clearTimeout);
    NIDIUM_DECL_JSCALL(btoa);
    NIDIUM_DECL_JSCALL(atob);
    NIDIUM_DECL_JSCALL(queueMicrotask);
    NIDIUM_DECL_JSCALL(structuredClone);

    NIDIUM_DECL_JSGETTER(__filename);
    NIDIUM_DECL_JSGETTER(__dirname);
    NIDIUM_DECL_JSGETTER(global);
private:
    NidiumJS *m_JS;
};


} // namespace Binding
} // namespace Nidium

#endif
