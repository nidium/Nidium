/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsctypes_h__
#define binding_jsctypes_h__

/*
    ctypes : the functions of a shared library called from JS. A part of
    js-ctypes, the FFI SpiderMonkey had, with the same names, over libffi :

        const libc = ctypes.open("libSystem.dylib");
        const getpid = libc.declare("getpid", ctypes.default_abi, ctypes.int32_t);

    What is there : open(), declare() and close(), default_abi, the types
    of C that are numbers (void_t, bool, char, int, int32_t, size_t, double...),
    voidptr_t and type.ptr, and type.array(n).

    - A pointer that is returned is an object (isNull(), readString()), which
      is given back as it is. One that is given can also be null, a typed
      array, an ArrayBuffer or a DataView (the address of its bytes), and
      a string for a pointer to char (its UTF-8 text, for the time of the call).
    - new (type.array(n))() is a typed array of n elements with address().
    - Integers of 64 bits are numbers : exact up to 2^53.

    Not there : StructType, callbacks, functions with a variable number of
    arguments, the other ABIs.

    Every class is registered in each isolate that has it (the main one, the
    one of the audio thread).
*/

#include <string>
#include <vector>

#if __has_include(<ffi/ffi.h>)
#include <ffi/ffi.h>
#else
#include <ffi.h>
#endif

#include "Binding/ClassMapper.h"

namespace Nidium {
namespace Binding {

// {{{ JSCType
/* A type : ctypes.int32_t, ctypes.char.ptr. Also what ctypes.default_abi is */
class JSCType : public ClassMapper<JSCType>
{
public:
    enum Kind {
        kVoid,
        kBool,
        kInt8,
        kUint8,
        kInt16,
        kUint16,
        kInt32,
        kUint32,
        kInt64,
        kUint64,
        kFloat,
        kDouble,
        kPointer,
        /* Not a type : the calling convention */
        kABI
    };

    /* |text| : a char, or a pointer to one (which a string can be given as) */
    JSCType(Kind kind, const std::string &name, bool text = false)
        : m_Kind(kind), m_Name(name), m_Text(text)
    {
    }

    virtual ~JSCType() {}

    static JSPropertySpec *ListProperties();
    static JSFunctionSpec *ListMethods();

    NIDIUM_DECL_JSTRACER()
    {
        m_Pointer.trace(trc);
    }

    ffi_type *ffi() const;

    /* In bytes */
    size_t size() const
    {
        return m_Kind == kVoid || m_Kind == kABI ? 0 : this->ffi()->size;
    }

    Kind m_Kind;
    std::string m_Name;
    bool m_Text;

protected:
    NIDIUM_DECL_JSGETTER(ptr);
    NIDIUM_DECL_JSGETTER(name);
    NIDIUM_DECL_JSGETTER(size);
    NIDIUM_DECL_JSCALL(array);
    NIDIUM_DECL_JSCALL(toString);

private:
    /* type.ptr, made when it's first asked : always the same object */
    JSHeap<v8::Object> m_Pointer;
};
// }}}

// {{{ JSCPointer
/* An address : what a function that returns a pointer gives, and address() of an array */
class JSCPointer : public ClassMapper<JSCPointer>
{
public:
    JSCPointer(void *address, const std::string &type) : m_Address(address), m_Type(type)
    {
    }

    virtual ~JSCPointer() {}

    /* |owner| : the object whose memory it is, which then lives as long as the pointer */
    static v8::Local<v8::Object> New(v8::Isolate *cx, void *address, const std::string &type,
                                     v8::Local<v8::Object> owner = v8::Local<v8::Object>());

    static JSFunctionSpec *ListMethods();

    NIDIUM_DECL_JSTRACER()
    {
        m_Owner.trace(trc);
    }

    void *m_Address;
    /* The name of its type, for toString() */
    std::string m_Type;

protected:
    NIDIUM_DECL_JSCALL(isNull);
    NIDIUM_DECL_JSCALL(readString);
    NIDIUM_DECL_JSCALL(toString);

private:
    JSHeap<v8::Object> m_Owner;
};
// }}}

// {{{ JSCLibrary
/* What ctypes.open() gives */
class JSCLibrary : public ClassMapper<JSCLibrary>
{
public:
    JSCLibrary(void *handle, const std::string &path) : m_Handle(handle), m_Path(path)
    {
    }

    virtual ~JSCLibrary();

    static JSFunctionSpec *ListMethods();

    /* Null once closed */
    void *m_Handle;
    std::string m_Path;

protected:
    NIDIUM_DECL_JSCALL(declare);
    NIDIUM_DECL_JSCALL(close);
};
// }}}

// {{{ JSCFunction
/*
    What a declared function calls : the JS function itself is one of the
    engine, and this is its data.
*/
class JSCFunction : public ClassMapper<JSCFunction>
{
public:
    struct Type {
        JSCType::Kind kind;
        bool text;
    };

    JSCFunction() {}
    virtual ~JSCFunction() {}

    NIDIUM_DECL_JSTRACER()
    {
        m_LibraryObject.trace(trc);
    }

    /* The native of every declared function */
    static void Call(const v8::FunctionCallbackInfo<v8::Value> &info);

    std::string m_Name;
    void *m_Address = nullptr;
    ffi_cif m_Cif;
    /* What m_Cif refers to */
    std::vector<ffi_type *> m_FFIArgs;
    std::vector<Type> m_Args;
    Type m_Result = { JSCType::kVoid, false };
    /* The name of the type of what is returned, for the pointers */
    std::string m_ResultName;

    /* Its library, which stays open as long as one of its functions lives */
    JSCLibrary *m_Library = nullptr;
    JSHeap<v8::Object> m_LibraryObject;
};
// }}}

class JSCTypes
{
public:
    /* The "ctypes" object of the global object of the current context */
    static void RegisterObject(v8::Isolate *cx);
};

} // namespace Binding
} // namespace Nidium

#endif
