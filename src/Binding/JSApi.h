/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsapi_h__
#define binding_jsapi_h__

/*
    All the headers of V8 needed by Nidium, plus some glue.
    This file should be included instead of <v8.h>.

    What a binding has to know :

    - |cx| is the isolate of the thread (v8::Isolate *). Its context is entered for
      as long as the thread runs JS : cx->GetCurrentContext() is always there.
    - A v8::Local is only valid in the v8::HandleScope it was made in. A native has
      one (V8 makes it), each call from C++ to JS has one (JSAutoEntry), and each turn
      of the loop has one for what is made outside of both. A native that loops over
      many values makes its own.
    - A native throws (JSUtils::ReportError() and the like) and returns false. A call
      into JS that threw gives an empty v8::MaybeLocal : the helpers of JSUtils return
      false then, and the exception goes on to whoever called.
    - What a native object keeps of JS is a v8::TracedReference, visited in its
      jsTrace() (see ClassMapper.h), never a v8::Local nor a raw pointer.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <v8.h>
#include <v8-cppgc.h>

#include <cppgc/allocation.h>
#include <cppgc/garbage-collected.h>
#include <cppgc/heap-consistency.h>
#include <cppgc/persistent.h>
#include <cppgc/visitor.h>

/*
    The slots of an object of a class declared with ExposeClass(cx, name,
    NIDIUM_JSCLASS_HAS_SLOTS(n)) : values kept with the object, read and written with
    JSUtils::GetSlot() and JSUtils::SetSlot(). They are internal fields of V8 ; the
    first one is not a slot, it tells an object of nidium from any other.
*/
#define NIDIUM_JSCLASS_HAS_SLOTS(n) (n)

/*
    What a class exposed with ClassMapper is known by : one per C++ class, for
    every isolate. Its address is what tells the classes apart.
*/
struct JSClass
{
    const char *name;
    /* Number of slots of its objects (JSUtils::GetSlot()) */
    int slots;
};

/* The methods of a class : a list that ends with JS_FS_END */
struct JSFunctionSpec
{
    const char *name;
    v8::FunctionCallback call;
    int nargs;
};

/* Its properties, each with a getter and maybe a setter : ends with JS_PS_END */
struct JSPropertySpec
{
    const char *name;
    v8::FunctionCallback getter;
    v8::FunctionCallback setter;
};

#define JS_FN(name, call, nargs, flags) { name, call, nargs }
#define JS_FS_END { nullptr, nullptr, 0 }
#define JS_PS_END { nullptr, nullptr, nullptr }

/* What jsTrace() is given, to show the JS values a native object keeps */
typedef cppgc::Visitor JSTracer;

/*
    Hold a char * version of a string, in UTF-8 unless encodeLatin1() is used :
    one byte per character (binary strings), what is outside of latin1 is lost.
*/
class JSAutoByteString
{
public:
    JSAutoByteString()
    {
    }

    JSAutoByteString(v8::Isolate *cx, v8::Local<v8::String> str)
    {
        if (!str.IsEmpty()) {
            this->encodeUtf8(cx, str);
        }
    }

    ~JSAutoByteString()
    {
        free(m_Bytes);
    }

    char *encodeLatin1(v8::Isolate *cx, v8::Local<v8::String> str)
    {
        this->reset();

        if (str.IsEmpty()) {
            return nullptr;
        }

        m_Length = str->Length();
        m_Bytes  = static_cast<char *>(malloc(m_Length + 1));

        str->WriteOneByte(cx, 0, m_Length,
                            reinterpret_cast<uint8_t *>(m_Bytes),
                            v8::String::WriteFlags::kNullTerminate);

        return m_Bytes;
    }

    char *encodeUtf8(v8::Isolate *cx, v8::Local<v8::String> str)
    {
        this->reset();

        if (str.IsEmpty()) {
            return nullptr;
        }

        /* Not strlen() afterwards : the string can contain null characters */
        m_Length = str->Utf8Length(cx);
        m_Bytes  = static_cast<char *>(malloc(m_Length + 1));

        /* A lone surrogate (valid in JS) becomes U+FFFD, not bytes that aren't UTF-8 (the same length) */
        str->WriteUtf8(cx, m_Bytes, m_Length + 1,
                       v8::String::WriteFlags::kNullTerminate
                           | v8::String::WriteFlags::kReplaceInvalidUtf8);

        return m_Bytes;
    }

    char *ptr() const
    {
        return m_Bytes;
    }

    size_t length() const
    {
        return m_Length;
    }

    bool operator!() const
    {
        return !m_Bytes;
    }

private:
    JSAutoByteString(const JSAutoByteString &) = delete;
    JSAutoByteString &operator=(const JSAutoByteString &) = delete;

    void reset()
    {
        free(m_Bytes);
        m_Bytes  = nullptr;
        m_Length = 0;
    }

    char *m_Bytes   = nullptr;
    size_t m_Length = 0;
};

/*
    What a native returns : args.rval(), and the parameter of a getter.
    Undefined until something is set.
*/
class JSRval
{
public:
    explicit JSRval(v8::ReturnValue<v8::Value> rv) : m_Rv(rv)
    {
    }

    void setUndefined()
    {
        m_Rv.SetUndefined();
    }

    void setNull()
    {
        m_Rv.SetNull();
    }

    void setBoolean(bool value)
    {
        m_Rv.Set(value);
    }

    void setInt32(int32_t value)
    {
        m_Rv.Set(value);
    }

    void setNumber(double value)
    {
        m_Rv.Set(value);
    }

    void setNumber(uint32_t value)
    {
        m_Rv.Set(value);
    }

    void setNumber(int32_t value)
    {
        m_Rv.Set(value);
    }

    void setNumber(int64_t value)
    {
        m_Rv.Set(static_cast<double>(value));
    }

    void setNumber(uint64_t value)
    {
        m_Rv.Set(static_cast<double>(value));
    }

    void setDouble(double value)
    {
        m_Rv.Set(value);
    }

    /* An empty handle is null : a string or an object that couldn't be made */
    void setString(v8::Local<v8::String> value)
    {
        if (value.IsEmpty()) {
            m_Rv.SetNull();
        } else {
            m_Rv.Set(value);
        }
    }

    void setObject(v8::Local<v8::Object> value)
    {
        this->setObjectOrNull(value);
    }

    void setObjectOrNull(v8::Local<v8::Object> value)
    {
        if (value.IsEmpty()) {
            m_Rv.SetNull();
        } else {
            m_Rv.Set(value);
        }
    }

    /* An empty handle is undefined */
    template <typename T>
    void set(v8::Local<T> value)
    {
        if (value.IsEmpty()) {
            m_Rv.SetUndefined();
        } else {
            m_Rv.Set(value);
        }
    }

    /* What a member that is traced, or a root, refers to */
    template <typename H>
    auto set(const H &held) -> decltype(held.get(), void())
    {
        this->set(held.get());
    }

    v8::Local<v8::Value> get() const
    {
        return m_Rv.Get();
    }

private:
    v8::ReturnValue<v8::Value> m_Rv;
};

/*
    The arguments of a native.
*/
class JSCallArgs
{
public:
    explicit JSCallArgs(const v8::FunctionCallbackInfo<v8::Value> &info)
        : m_Info(info)
    {
    }

    unsigned length() const
    {
        return static_cast<unsigned>(m_Info.Length());
    }

    /* Undefined for an argument that isn't given */
    v8::Local<v8::Value> operator[](unsigned i) const
    {
        return m_Info[static_cast<int>(i)];
    }

    v8::Local<v8::Value> get(unsigned i) const
    {
        return m_Info[static_cast<int>(i)];
    }

    bool hasDefined(unsigned i) const
    {
        return i < this->length() && !m_Info[static_cast<int>(i)]->IsUndefined();
    }

    JSRval rval() const
    {
        return JSRval(m_Info.GetReturnValue());
    }

    v8::Local<v8::Value> thisv() const
    {
        return m_Info.This();
    }

    bool isConstructing() const
    {
        return m_Info.IsConstructCall();
    }

    v8::Local<v8::Value> newTarget() const
    {
        return m_Info.NewTarget();
    }

    v8::Isolate *isolate() const
    {
        return m_Info.GetIsolate();
    }

    const v8::FunctionCallbackInfo<v8::Value> &info() const
    {
        return m_Info;
    }

    /* Throws a TypeError and returns false when less than |required| are given */
    bool requireAtLeast(v8::Isolate *cx, const char *name, unsigned required) const;

private:
    const v8::FunctionCallbackInfo<v8::Value> &m_Info;
};

/*
    A reference to a JS value kept by a native object, which must trace it in
    its jsTrace() (NIDIUM_DECL_JSTRACER) : what isn't traced is collected, and
    the reference then points to nothing.

        JSHeap<v8::Object> m_Callback;
        ...
        m_Callback = obj;                      // or set(cx, obj), = nullptr
        v8::Local<v8::Object> cb = m_Callback; // or get(cx)
        m_Callback.trace(trc);
*/
template <typename T>
class JSHeap
{
public:
    JSHeap() = default;

    JSHeap(v8::Isolate *cx, v8::Local<T> val)
    {
        this->set(cx, val);
    }

    /* In the current isolate */
    template <typename S>
    JSHeap(v8::Local<S> val)
    {
        this->set(v8::Isolate::GetCurrent(), v8::Local<T>(val));
    }

    JSHeap(std::nullptr_t)
    {
    }

    void set(v8::Isolate *cx, v8::Local<T> val)
    {
        if (val.IsEmpty()) {
            m_Ref.Reset();
        } else {
            m_Ref.Reset(cx, val);
        }
    }

    template <typename S>
    JSHeap &operator=(v8::Local<S> val)
    {
        this->set(v8::Isolate::GetCurrent(), v8::Local<T>(val));

        return *this;
    }

    JSHeap &operator=(std::nullptr_t)
    {
        m_Ref.Reset();

        return *this;
    }

    void reset()
    {
        m_Ref.Reset();
    }

    v8::Local<T> get(v8::Isolate *cx) const
    {
        return m_Ref.Get(cx);
    }

    v8::Local<T> get() const
    {
        return m_Ref.Get(v8::Isolate::GetCurrent());
    }

    template <typename S>
    operator v8::Local<S>() const
    {
        return this->get();
    }

    explicit operator bool() const
    {
        return !m_Ref.IsEmpty();
    }

    bool isEmpty() const
    {
        return m_Ref.IsEmpty();
    }

    template <typename S>
    bool operator==(v8::Local<S> other) const
    {
        return m_Ref == other;
    }

    bool operator==(std::nullptr_t) const
    {
        return m_Ref.IsEmpty();
    }

    bool operator!=(std::nullptr_t) const
    {
        return !m_Ref.IsEmpty();
    }

    void trace(JSTracer *trc) const
    {
        trc->Trace(m_Ref);
    }

private:
    v8::TracedReference<T> m_Ref;
};

/*
    The same for what isn't traced : a root, until it's reset or destroyed.
    Never in a native object for a JS object that can lead back to its own
    (a cycle the collector can't see, which is then kept for ever).
*/
template <typename T>
class JSPersistent
{
public:
    JSPersistent() = default;

    explicit JSPersistent(v8::Isolate *cx)
    {
    }

    /* Kept from the roots of SpiderMonkey, which had to be given a context */
    void init(v8::Isolate *cx)
    {
    }

    bool initialized() const
    {
        return true;
    }

    JSPersistent(v8::Isolate *cx, v8::Local<T> val)
    {
        this->set(cx, val);
    }

    void set(v8::Isolate *cx, v8::Local<T> val)
    {
        if (val.IsEmpty()) {
            m_Ref.Reset();
        } else {
            m_Ref.Reset(cx, val);
        }
    }

    template <typename S>
    JSPersistent &operator=(v8::Local<S> val)
    {
        this->set(v8::Isolate::GetCurrent(), v8::Local<T>(val));

        return *this;
    }

    JSPersistent &operator=(std::nullptr_t)
    {
        m_Ref.Reset();

        return *this;
    }

    void reset()
    {
        m_Ref.Reset();
    }

    v8::Local<T> get(v8::Isolate *cx) const
    {
        return m_Ref.Get(cx);
    }

    v8::Local<T> get() const
    {
        return m_Ref.Get(v8::Isolate::GetCurrent());
    }

    template <typename S>
    operator v8::Local<S>() const
    {
        return this->get();
    }

    explicit operator bool() const
    {
        return !m_Ref.IsEmpty();
    }

    bool isEmpty() const
    {
        return m_Ref.IsEmpty();
    }

private:
    v8::Global<T> m_Ref;
};

namespace Nidium {
namespace Binding {

/*
    Around the call of a native by its trampoline (JSNativeCall, ClassMapper) :

    - JSUtils::Throw() throws to the caller while one is there, instead of
      guessing from the stack whether anything would catch (a native given to
      promise.then() has no JS under it, and its error has to reject).
    - A native that returns false has thrown, or the isolate is terminating :
      one that returns false without throwing gives undefined to JS, which
      debug builds stop at.
*/
class JSNativeScope
{
public:
    explicit JSNativeScope(v8::Isolate *cx) : m_Cx(cx)
    {
        Depth()++;
    }

    ~JSNativeScope()
    {
        Depth()--;
    }

    void returned(bool ok) const
    {
#ifdef NIDIUM_DEBUG
        if (!ok && !m_Cx->HasPendingException()
            && !m_Cx->IsExecutionTerminating()) {
            fprintf(stderr,
                    "nidium: a native returned false without throwing\n");
            abort();
        }
#else
        (void)ok;
#endif
    }

    /* How many of them the thread has (JSUtils.cpp) */
    static int &Depth();

private:
    v8::Isolate *m_Cx;
};

} // namespace Binding
} // namespace Nidium

/*
    A function of V8 from a native that isn't a method of a class :

        static bool Foo(v8::Isolate *cx, JSCallArgs &args);     // false : it threw
        JS_FN("foo", JSNativeCall<Foo>, 1, 0)
*/
template <bool (*Native)(v8::Isolate *, JSCallArgs &)>
void JSNativeCall(const v8::FunctionCallbackInfo<v8::Value> &info)
{
    JSCallArgs args(info);
    Nidium::Binding::JSNativeScope scope(info.GetIsolate());

    scope.returned(Native(info.GetIsolate(), args));
}

#endif
