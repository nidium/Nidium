/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsutils_h__
#define binding_jsutils_h__

#include <mutex>

#include "Binding/JSApi.h"

#include <js/experimental/TypedData.h>
#include <type_traits>
#include "Binding/JSInstancePtr.h"

#include "Binding/JSMacros.h"
#include "Binding/JSArgs.h"

namespace Nidium {
namespace Binding {

struct NidiumConstDoubleSpec
{
    const char *name;
    double val;
};

class JSUtils
{
public:
    /*
        The memory of |value|, a typed array of the kind of T (float : Float32Array, double :
        Float64Array, int32_t, uint32_t, int16_t, uint16_t, int8_t, uint8_t), and its length in
        elements ; null when it's something else (nothing is thrown : nothing may call the engine
        while |nogc| lives, and the pointer is valid only then). WithTypedArray() does it all.
    */
    template<typename T>
    static T *TypedArrayData(JS::HandleValue value,
                             size_t *length,
                             const JS::AutoRequireNoGC &nogc)
    {
        bool shared   = false;
        T *data       = nullptr;
        JSObject *obj = value.isObject() ? &value.toObject() : nullptr;

        if (obj) {
            if constexpr (std::is_same_v<T, float>) {
                data = JS_IsFloat32Array(obj)
                           ? JS_GetFloat32ArrayData(obj, &shared, nogc)
                           : nullptr;
            } else if constexpr (std::is_same_v<T, double>) {
                data = JS_IsFloat64Array(obj)
                           ? JS_GetFloat64ArrayData(obj, &shared, nogc)
                           : nullptr;
            } else if constexpr (std::is_same_v<T, int32_t>) {
                data = JS_IsInt32Array(obj)
                           ? JS_GetInt32ArrayData(obj, &shared, nogc)
                           : nullptr;
            } else if constexpr (std::is_same_v<T, uint32_t>) {
                data = JS_IsUint32Array(obj)
                           ? JS_GetUint32ArrayData(obj, &shared, nogc)
                           : nullptr;
            } else if constexpr (std::is_same_v<T, int16_t>) {
                data = JS_IsInt16Array(obj)
                           ? JS_GetInt16ArrayData(obj, &shared, nogc)
                           : nullptr;
            } else if constexpr (std::is_same_v<T, uint16_t>) {
                data = JS_IsUint16Array(obj)
                           ? JS_GetUint16ArrayData(obj, &shared, nogc)
                           : nullptr;
            } else if constexpr (std::is_same_v<T, int8_t>) {
                data = JS_IsInt8Array(obj)
                           ? JS_GetInt8ArrayData(obj, &shared, nogc)
                           : nullptr;
            } else if constexpr (std::is_same_v<T, uint8_t>) {
                data = JS_IsUint8Array(obj)
                           ? JS_GetUint8ArrayData(obj, &shared, nogc)
                           : nullptr;
            }
        }

        *length = data ? JS_GetTypedArrayLength(obj) : 0;

        return data;
    }

    /*
        Calls |use|(data, length) with the memory of |value|, a typed array of the kind of T, without
        a copy : how a native module gives one to C (docs/guide/native/native-modules.md). |use| may
        not call the engine (nothing may be collected while it has the pointer). False, with an
        exception thrown after, when |value| isn't such an array. Give C the length too, always.
    */
    template<typename T, typename F>
    static bool WithTypedArray(JSContext *cx, JS::HandleValue value, F &&use)
    {
        bool found = false;

        {
            JS::AutoCheckCannotGC nogc;
            size_t length = 0;
            T *data       = TypedArrayData<T>(value, &length, nogc);

            if (data) {
                found = true;
                use(data, length);
            }
        }

        if (!found) {
            JS_ReportErrorUTF8(cx,
                               "Not a typed array of the kind expected (a %s)",
                               std::is_same_v<T, float>    ? "Float32Array"
                               : std::is_same_v<T, double> ? "Float64Array"
                                                           : "typed array");
        }

        return found;
    }

    /*
        Define some read-only numbers. The list ends with a null name.
    */
    static bool DefineConstDoubles(JSContext *cx,
                                   JS::HandleObject obj,
                                   const NidiumConstDoubleSpec *cds);

    /*
        Pointer associated to an object. The JSClass of the object must have
        been declared with NIDIUM_JSCLASS_HAS_PRIVATE/NIDIUM_JSCLASS_HAS_SLOTS
    */
    static void *GetPrivate(JSObject *obj)
    {
        return JS::GetMaybePtrFromReservedSlot<void>(
            obj, NIDIUM_JSCLASS_PRIVATE_SLOT);
    }

    static void SetPrivate(JSObject *obj, void *ptr)
    {
        JS::SetReservedSlot(obj, NIDIUM_JSCLASS_PRIVATE_SLOT,
                            ptr ? JS::PrivateValue(ptr) : JS::UndefinedValue());
    }

    static JS::Value GetSlot(JSObject *obj, uint32_t slot)
    {
        return JS::GetReservedSlot(obj, slot + 1);
    }

    static void SetSlot(JSObject *obj, uint32_t slot, const JS::Value &val)
    {
        JS::SetReservedSlot(obj, slot + 1, val);
    }

    /*
        Every call from C++ to JS must use one of these methods (or
        instantiate a JSAutoEntry), otherwise uncaught exceptions are not
        reported, and the jobs of the Promises are not executed.
    */
    static bool CallFunctionValue(JSContext *cx,
                                  JS::HandleObject obj,
                                  JS::HandleValue fval,
                                  const JS::HandleValueArray &args,
                                  JS::MutableHandleValue rval);
    static bool CallFunction(JSContext *cx,
                             JS::HandleObject obj,
                             JS::HandleFunction fun,
                             const JS::HandleValueArray &args,
                             JS::MutableHandleValue rval);
    static bool CallFunctionName(JSContext *cx,
                                 JS::HandleObject obj,
                                 const char *name,
                                 const JS::HandleValueArray &args,
                                 JS::MutableHandleValue rval);

    /*
        Log, and clear, the pending exception.
        Returns false if there was nothing to report.
    */
    // |promise| : the exception is the reason of this promise, that nobody handled
    static bool ReportPendingException(JSContext *cx,
                                       JS::HandleObject promise = nullptr);

    /*
        Compile the body of a function, without arguments, encoded in UTF-8.
        If |scope| is given, it's added to the scope of the function.
    */
    static JSFunction *CompileFunction(JSContext *cx,
                                       JS::CompileOptions &options,
                                       const char *body,
                                       size_t len,
                                       JS::HandleObject scope = nullptr);

    /* Throws a TypeError with this message (UTF-8). Always returns false */
    static bool ThrowTypeError(JSContext *cx, const char *message);

    /*
        Structured clone algorithm, see NidiumJS::m_JsScc.
        |data| is a contiguous buffer, that can be given to another thread or
        stored. It must be released with free().
    */
    static bool WriteStructuredClone(JSContext *cx,
                                     JS::HandleValue val,
                                     uint64_t **data,
                                     size_t *nbytes,
                                     void *closure = nullptr);
    static bool ReadStructuredClone(JSContext *cx,
                                    const void *data,
                                    size_t nbytes,
                                    JS::MutableHandleValue val,
                                    void *closure = nullptr);

    /*
        output a jsval corresponding to the given data.
        Encoding accepts : utf8, NULL, anything else.
        In case encoding is NULL, the jsval is an arraybuffer.
    */
    static bool StrToJsval(JSContext *cx,
                           const char *buf,
                           size_t len,
                           JS::MutableHandleValue jval,
                           const char *encoding);

    /*
        Convert a JS::Value to a double and return true if it's a string representing a percentage.
        e.g.

        val == "90%" returns true  and set out to 90.00
        val ==  90   returns false and set out to 90.00
    */
    static bool ValuePercent(JSContext *cx, JS::HandleValue val, double *out);

    static JSString *NewStringWithEncoding(JSContext *cx,
                                           const char *buf,
                                           size_t len,
                                           const char *encoding);

    static char16_t *
    Utf8ToUtf16(JSContext *cx, const char *str, size_t len, size_t *outputlen);
    /*
        Create a string from text coming from the system or the network : paths,
        environment, ... It's decoded as UTF-8, or as latin1 if it isn't valid.
    */
    static JSString *NewString(JSContext *cx, const char *str, size_t len);
    static JSString *NewString(JSContext *cx, const char *str);

    static char *CurrentJSCaller(JSContext *cx = NULL);

    static bool ReportIfNotFunction(JSContext *cx, JS::HandleValue val);

    static JSObject *NewArrayBufferWithCopiedContents(JSContext *cx,
        size_t len, const void *data);
};

// {{{ JSAutoEntry
/*
    Must be on the stack while C++ is running some JS. When the outermost
    JSAutoEntry of the thread is destroyed :
        - the uncaught exception, if any, is reported
        - the jobs of the Promises are executed
*/
class JSAutoEntry
{
public:
    explicit JSAutoEntry(JSContext *cx);
    ~JSAutoEntry();

    /* Number of times this thread called into JS (the nested calls don't count) */
    static uint64_t Count();

private:
    JSContext *m_Cx;
};
// }}}

// {{{ JSTransferable
/*
    Move a value from a thread to another one. Once set(), the instance must only
    be used by the thread of the destination context.
*/
class JSTransferable
{
public:
    /* The value is given to the main global of the thread of |destCx| */
    explicit JSTransferable(JSContext *destCx) : m_DestCx(destCx)
    {
    }

    JSTransferable(JSContext *cx, JSContext *destCx, JS::HandleValue val)
        : JSTransferable(destCx)
    {
        this->set(cx, val);
    }

    bool isSet()
    {
        std::lock_guard<std::mutex> lock(m_DataLock);

        return m_Data != nullptr
               || (m_Val.initialized() && !m_Val.get().isNullOrUndefined());
    }

    virtual bool set(JSContext *cx, JS::HandleValue val);

    JS::Value get();

    JSContext *getJSContext()
    {
        return m_DestCx;
    }

    void setPrivate(void *priv)
    {
        m_Private = priv;
    }
    template <typename T>
    T *getPrivate()
    {
        return reinterpret_cast<T *>(m_Private);
    }

    virtual ~JSTransferable();

protected:
    // Initialized by the first call to get() : this can only be done by the thread
    // of m_DestCx
    JS::PersistentRootedValue m_Val;
    JSContext *m_DestCx = nullptr;
    /*
        The serialized value, until the destination thread reads it.
        set() and get() are called by different threads.
    */
    std::mutex m_DataLock;
    uint64_t *m_Data    = nullptr;
    size_t m_Bytes      = 0;

private:
    void *m_Private = nullptr;

    bool transfert();
};

class JSTransferableFunction : public JSTransferable
{
public:
    explicit JSTransferableFunction(JSContext *destCx)
        : JSTransferable(destCx) {}

    bool set(JSContext *cx, JS::HandleValue val) override;
    bool call(JS::HandleObject obj,
              JS::HandleValueArray params,
              JS::MutableHandleValue rval);

    virtual ~JSTransferableFunction(){}
};
// }}}

// {{{ JSObjectBuilder
class JSObjectBuilder
{
public:
    JSObjectBuilder(JSContext *cx, const JSClass *clasp = NULL) : m_Obj(cx)
    {
        m_Cx  = cx;
        m_Obj = JS_NewObject(m_Cx, clasp);
    };

    JSObjectBuilder(JSContext *cx, JS::HandleObject wrapped) : m_Obj(cx)
    {
        m_Obj = wrapped;
        m_Cx  = cx;
    };

    void set(const char *name, JS::HandleValue jval)
    {
        JS::RootedObject obj(m_Cx, m_Obj);
        NIDIUM_JSOBJ_SET_PROP(obj, name, jval);
    }

    void set(const char *name, JS::HandleObject jobj)
    {
        JS::RootedObject obj(m_Cx, m_Obj);
        JS::RootedValue jval(m_Cx);
        jval.setObjectOrNull(jobj);
        NIDIUM_JSOBJ_SET_PROP(obj, name, jval);
    }

    /*
        Rooted objects and heap references convert both to a handle and to a
        boolean: without these, the call is ambiguous or sets a boolean
    */
    void set(const char *name, const JSInstancePtr &jobj)
    {
        JS::RootedObject robj(m_Cx, jobj);
        this->set(name, JS::HandleObject(robj));
    }

    void set(const char *name, const JS::Heap<JSObject *> &jobj)
    {
        JS::RootedObject robj(m_Cx, jobj);
        this->set(name, JS::HandleObject(robj));
    }

    void set(const char *name, const JS::Rooted<JSObject *> &jobj)
    {
        this->set(name, JS::HandleObject(jobj));
    }

    void set(const char *name, JS::HandleString value)
    {
        JS::RootedObject obj(m_Cx, m_Obj);
        NIDIUM_JSOBJ_SET_PROP_STR(obj, name, value);
    }

    void set(const char *name, JSString *str)
    {
        ndm_log(NDM_LOG_ERROR, "JSUtils", "JSObjectBuilder using a JSString is deprecated");
        exit(1);
    }

    void set(const char *name, const char *value)
    {
        JS::RootedObject obj(m_Cx, m_Obj);
        NIDIUM_JSOBJ_SET_PROP_CSTR(obj, name, value);
    }

    void set(const char *name, uint32_t value)
    {
        JS::RootedObject obj(m_Cx, m_Obj);
        NIDIUM_JSOBJ_SET_PROP_INT(obj, name, value);
    }

    void set(const char *name, int32_t value)
    {
        JS::RootedObject obj(m_Cx, m_Obj);
        NIDIUM_JSOBJ_SET_PROP_INT(obj, name, value);
    }

    void set(const char *name, double value)
    {
        JS::RootedObject obj(m_Cx, m_Obj);
        NIDIUM_JSOBJ_SET_PROP(obj, name, value);
    }

    void set(const char *name, bool value)
    {
        JS::RootedObject obj(m_Cx, m_Obj);
        NIDIUM_JSOBJ_SET_PROP(obj, name, value);
    }

    JSObject *obj() const
    {
        return m_Obj;
    }

    JS::Value jsval() const
    {
        return JS::ObjectValue(*m_Obj);
    }

    operator JSObject *()
    {
        return m_Obj;
    }

    operator JS::Value()
    {
        return JS::ObjectValue(*m_Obj);
    }

    ~JSObjectBuilder(){};

private:
    JS::PersistentRootedObject m_Obj;
    JSContext *m_Cx;
};
// }}}

} // namespace Binding
} // namespace Nidium

#endif
