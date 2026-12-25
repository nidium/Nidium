/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSCTypes.h"

#include <stdio.h>
#include <string.h>

#include "Binding/JSUtils.h"
#include "Core/Library.h"
#include "Core/Port.h"

namespace Nidium {
namespace Binding {

namespace Library = Core::Library;

// {{{ Types
/* An integer of C by its size and its sign */
template <typename T>
static constexpr JSCType::Kind IntegerKind()
{
    if (static_cast<T>(-1) < static_cast<T>(0)) {
        return sizeof(T) == 1   ? JSCType::kInt8
               : sizeof(T) == 2 ? JSCType::kInt16
               : sizeof(T) == 4 ? JSCType::kInt32
                                : JSCType::kInt64;
    }

    return sizeof(T) == 1   ? JSCType::kUint8
           : sizeof(T) == 2 ? JSCType::kUint16
           : sizeof(T) == 4 ? JSCType::kUint32
                            : JSCType::kUint64;
}

static const struct {
    const char *name;
    JSCType::Kind kind;
    bool text;
} g_Types[] = {
    { "void_t", JSCType::kVoid, false },
    { "bool", JSCType::kBool, false },
    { "char", IntegerKind<char>(), true },
    { "signed_char", JSCType::kInt8, true },
    { "unsigned_char", JSCType::kUint8, true },
    { "short", IntegerKind<short>(), false },
    { "unsigned_short", IntegerKind<unsigned short>(), false },
    { "int", IntegerKind<int>(), false },
    { "unsigned_int", IntegerKind<unsigned int>(), false },
    { "long", IntegerKind<long>(), false },
    { "unsigned_long", IntegerKind<unsigned long>(), false },
    { "long_long", IntegerKind<long long>(), false },
    { "unsigned_long_long", IntegerKind<unsigned long long>(), false },
    { "int8_t", JSCType::kInt8, false },
    { "uint8_t", JSCType::kUint8, false },
    { "int16_t", JSCType::kInt16, false },
    { "uint16_t", JSCType::kUint16, false },
    { "int32_t", JSCType::kInt32, false },
    { "uint32_t", JSCType::kUint32, false },
    { "int64_t", JSCType::kInt64, false },
    { "uint64_t", JSCType::kUint64, false },
    { "size_t", IntegerKind<size_t>(), false },
    { "ssize_t", IntegerKind<ssize_t>(), false },
    { "intptr_t", IntegerKind<intptr_t>(), false },
    { "uintptr_t", IntegerKind<uintptr_t>(), false },
    { "float", JSCType::kFloat, false },
    { "float32_t", JSCType::kFloat, false },
    { "double", JSCType::kDouble, false },
    { "float64_t", JSCType::kDouble, false },
};

/*
    libffi : linked on macOS (a library of the system), loaded on Linux (NIDIUM_FFI_RUNTIME) when the
    first function is declared. Its library has another number from one distribution to the next
    (libffi.so.8, .7, .6) : a release that links one doesn't start where it isn't.
*/
#ifdef NIDIUM_FFI_RUNTIME
namespace {
struct LibFFI
{
    bool loaded = false;
    ffi_status (
        *prepCif)(ffi_cif *, ffi_abi, unsigned int, ffi_type *, ffi_type **)
        = nullptr;
    void (*call)(ffi_cif *, void (*)(void), void *, void **) = nullptr;
    ffi_type *uint8, *sint8, *uint16, *sint16, *uint32, *sint32, *uint64,
        *sint64, *float_, *double_, *pointer, *void_;
};

const LibFFI &FFI()
{
    static LibFFI ffi = [] {
        LibFFI found;
        void *handle = nullptr;

        for (const char *name :
             { "libffi.so.8", "libffi.so.7", "libffi.so.6", "libffi.so" }) {
            if ((handle = Library::Open(name))) {
                break;
            }
        }

        if (!handle) {
            return found;
        }

        auto type = [handle](const char *name) {
            return static_cast<ffi_type *>(Library::Symbol(handle, name));
        };

        found.prepCif = reinterpret_cast<decltype(found.prepCif)>(
            Library::Symbol(handle, "ffi_prep_cif"));
        found.call
            = reinterpret_cast<decltype(found.call)>(Library::Symbol(handle, "ffi_call"));
        found.uint8   = type("ffi_type_uint8");
        found.sint8   = type("ffi_type_sint8");
        found.uint16  = type("ffi_type_uint16");
        found.sint16  = type("ffi_type_sint16");
        found.uint32  = type("ffi_type_uint32");
        found.sint32  = type("ffi_type_sint32");
        found.uint64  = type("ffi_type_uint64");
        found.sint64  = type("ffi_type_sint64");
        found.float_  = type("ffi_type_float");
        found.double_ = type("ffi_type_double");
        found.pointer = type("ffi_type_pointer");
        found.void_   = type("ffi_type_void");
        found.loaded = found.prepCif && found.call && found.uint8 && found.sint8
                       && found.uint16 && found.sint16 && found.uint32
                       && found.sint32 && found.uint64 && found.sint64
                       && found.float_ && found.double_ && found.pointer
                       && found.void_;

        return found;
    }();

    return ffi;
}
} // namespace

#define NIDIUM_FFI_TYPE(name, field) (FFI().field)
#define NIDIUM_FFI_PREP_CIF (FFI().prepCif)
#define NIDIUM_FFI_CALL (FFI().call)
#else
#define NIDIUM_FFI_TYPE(name, field) (&ffi_type_##name)
#define NIDIUM_FFI_PREP_CIF ffi_prep_cif
#define NIDIUM_FFI_CALL ffi_call
#endif

static ffi_type *FFIType(JSCType::Kind kind)
{
    switch (kind) {
        case JSCType::kBool:
        case JSCType::kUint8:
            return NIDIUM_FFI_TYPE(uint8, uint8);
        case JSCType::kInt8:
            return NIDIUM_FFI_TYPE(sint8, sint8);
        case JSCType::kInt16:
            return NIDIUM_FFI_TYPE(sint16, sint16);
        case JSCType::kUint16:
            return NIDIUM_FFI_TYPE(uint16, uint16);
        case JSCType::kInt32:
            return NIDIUM_FFI_TYPE(sint32, sint32);
        case JSCType::kUint32:
            return NIDIUM_FFI_TYPE(uint32, uint32);
        case JSCType::kInt64:
            return NIDIUM_FFI_TYPE(sint64, sint64);
        case JSCType::kUint64:
            return NIDIUM_FFI_TYPE(uint64, uint64);
        case JSCType::kFloat:
            return NIDIUM_FFI_TYPE(float, float_);
        case JSCType::kDouble:
            return NIDIUM_FFI_TYPE(double, double_);
        case JSCType::kPointer:
            return NIDIUM_FFI_TYPE(pointer, pointer);
        default:
            return NIDIUM_FFI_TYPE(void, void_);
    }
}

ffi_type *JSCType::ffi() const
{
    return FFIType(m_Kind);
}

/* The type a value is : null with a TypeError when it isn't one */
static JSCType *TypeOf(v8::Isolate *cx, v8::Local<v8::Value> value, const char *what)
{
    JSCType *type = JSCType::GetInstance(value);

    if (!type || type->m_Kind == JSCType::kABI) {
        JSUtils::ReportError(cx, "ctypes: %s is not a type", what);
        return nullptr;
    }

    return type;
}

bool JSCType::JSGetter_ptr(v8::Isolate *cx, JSRval vp)
{
    if (m_Kind == kABI) {
        vp.setUndefined();
        return true;
    }

    if (!m_Pointer) {
        JSCType *pointer          = new JSCType(kPointer, m_Name + ".ptr", m_Text && m_Kind != kPointer);
        v8::Local<v8::Object> obj = JSCType::CreateObject(cx, pointer);

        if (obj.IsEmpty()) {
            delete pointer;
            return false;
        }

        m_Pointer.set(cx, obj);
    }

    vp.setObject(m_Pointer.get(cx));

    return true;
}

bool JSCType::JSGetter_name(v8::Isolate *cx, JSRval vp)
{
    vp.setString(JSUtils::NewString(cx, m_Name.c_str(), m_Name.size()));

    return true;
}

bool JSCType::JSGetter_size(v8::Isolate *cx, JSRval vp)
{
    if (m_Kind == kVoid || m_Kind == kABI) {
        vp.setUndefined();
    } else {
        vp.setNumber(static_cast<uint32_t>(this->size()));
    }

    return true;
}

bool JSCType::JS_toString(v8::Isolate *cx, JSCallArgs &args)
{
    std::string text = (m_Kind == kABI ? "ctypes." : "type ") + m_Name;

    args.rval().setString(JSUtils::NewString(cx, text.c_str(), text.size()));

    return true;
}

/*
    address() of an array : the address of its first element. The pointer
    keeps the array alive, and the bytes of a buffer never move.
*/
static void ArrayAddress(const v8::FunctionCallbackInfo<v8::Value> &info)
{
    v8::Isolate *cx = info.GetIsolate();

    if (!info.This()->IsArrayBufferView()) {
        JSUtils::ReportError(cx, "ctypes: address() is called on something that is not an array");
        return;
    }

    v8::Local<v8::Object> obj = JSCPointer::New(cx, JSUtils::ViewData(info.This()), "voidptr_t", info.This());

    if (!obj.IsEmpty()) {
        info.GetReturnValue().Set(obj);
    }
}

/* What type.array(n) returns : called with new or without, it makes the array */
static void ArrayNew(const v8::FunctionCallbackInfo<v8::Value> &info)
{
    v8::Isolate *cx                = info.GetIsolate();
    v8::Local<v8::Context> context = cx->GetCurrentContext();
    /* The type and the length */
    v8::Local<v8::Array> data = info.DataV2().As<v8::Value>().As<v8::Array>();
    v8::Local<v8::Value> typeValue, lengthValue;

    if (!data->Get(context, 0).ToLocal(&typeValue) || !data->Get(context, 1).ToLocal(&lengthValue)) {
        return;
    }

    JSCType *type   = JSCType::GetInstance(typeValue);
    uint32_t length = lengthValue.As<v8::Uint32>()->Value();
    v8::Local<v8::ArrayBuffer> buffer;

    /* Its own buffer, also when it's small : a typed array made alone can be in the heap of JS, and move */
    if (!type || !v8::ArrayBuffer::MaybeNew(cx, static_cast<size_t>(length) * type->size()).ToLocal(&buffer)) {
        JSUtils::ThrowRangeError(cx, "ctypes: the array is too big");
        return;
    }

    v8::Local<v8::Object> array;

    switch (type->m_Kind) {
        case JSCType::kInt8:
            array = v8::Int8Array::New(buffer, 0, length);
            break;
        case JSCType::kBool:
        case JSCType::kUint8:
            array = v8::Uint8Array::New(buffer, 0, length);
            break;
        case JSCType::kInt16:
            array = v8::Int16Array::New(buffer, 0, length);
            break;
        case JSCType::kUint16:
            array = v8::Uint16Array::New(buffer, 0, length);
            break;
        case JSCType::kInt32:
            array = v8::Int32Array::New(buffer, 0, length);
            break;
        case JSCType::kUint32:
            array = v8::Uint32Array::New(buffer, 0, length);
            break;
        case JSCType::kFloat:
            array = v8::Float32Array::New(buffer, 0, length);
            break;
        case JSCType::kDouble:
            array = v8::Float64Array::New(buffer, 0, length);
            break;
        default:
            /* JS_array() refused the others */
            return;
    }

    if (!JSUtils::DefineFunction(cx, array, "address", ArrayAddress, 0)) {
        return;
    }

    info.GetReturnValue().Set(array);
}

bool JSCType::JS_array(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Context> context = cx->GetCurrentContext();

    if (!args[0]->IsUint32()) {
        return JSUtils::ReportError(cx, "ctypes: the length of an array is a positive integer");
    }

    switch (m_Kind) {
        case kVoid:
        case kInt64:
        case kUint64:
        case kPointer:
        case kABI:
            /* An array is a typed array, whose elements are numbers */
            return JSUtils::ReportError(cx, "ctypes: an array of %s isn't supported", m_Name.c_str());
        default:
            break;
    }

    v8::Local<v8::Array> data = v8::Array::New(cx, 2);
    v8::Local<v8::Function> function;
    std::string name = m_Name + "[" + std::to_string(args[0].As<v8::Uint32>()->Value()) + "]";

    if (data->Set(context, 0, args.thisv()).IsNothing() || data->Set(context, 1, args[0]).IsNothing()
        || !v8::Function::New(context, ArrayNew, data, 0, v8::ConstructorBehavior::kAllow).ToLocal(&function)) {
        return false;
    }

    function->SetName(JSUtils::NewString(cx, name.c_str(), name.size()));
    args.rval().setObject(function);

    return true;
}

JSPropertySpec *JSCType::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_G(JSCType, ptr),
        CLASSMAPPER_PROP_G(JSCType, name),
        CLASSMAPPER_PROP_G(JSCType, size),
        JS_PS_END
    };

    return props;
}

JSFunctionSpec *JSCType::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSCType, array, 1),
        CLASSMAPPER_FN(JSCType, toString, 0),
        JS_FS_END
    };

    return funcs;
}
// }}}

// {{{ Pointers
v8::Local<v8::Object> JSCPointer::New(v8::Isolate *cx, void *address, const std::string &type,
                                      v8::Local<v8::Object> owner)
{
    JSCPointer *pointer       = new JSCPointer(address, type);
    v8::Local<v8::Object> obj = JSCPointer::CreateObject(cx, pointer);

    if (obj.IsEmpty()) {
        delete pointer;
        return obj;
    }

    if (!owner.IsEmpty()) {
        pointer->m_Owner.set(cx, owner);
    }

    return obj;
}

bool JSCPointer::JS_isNull(v8::Isolate *cx, JSCallArgs &args)
{
    args.rval().setBoolean(m_Address == nullptr);

    return true;
}

/* The text at this address, which ends with a zero : UTF-8 */
bool JSCPointer::JS_readString(v8::Isolate *cx, JSCallArgs &args)
{
    if (!m_Address) {
        return JSUtils::ReportError(cx, "ctypes: readString() of a null pointer");
    }

    args.rval().setString(JSUtils::NewString(cx, static_cast<const char *>(m_Address)));

    return true;
}

bool JSCPointer::JS_toString(v8::Isolate *cx, JSCallArgs &args)
{
    char address[32];

    snprintf(address, sizeof(address), "0x%llx",
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(m_Address)));

    std::string text = "ctypes." + m_Type + "(" + address + ")";

    args.rval().setString(JSUtils::NewString(cx, text.c_str(), text.size()));

    return true;
}

JSFunctionSpec *JSCPointer::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSCPointer, isNull, 0),
        CLASSMAPPER_FN(JSCPointer, readString, 0),
        CLASSMAPPER_FN(JSCPointer, toString, 0),
        JS_FS_END
    };

    return funcs;
}
// }}}

// {{{ Calls
/* An argument or what is returned, as C has it */
union CValue {
    int8_t i8;
    uint8_t u8;
    int16_t i16;
    uint16_t u16;
    int32_t i32;
    uint32_t u32;
    int64_t i64;
    uint64_t u64;
    float f;
    double d;
    void *p;
    /* What libffi returns the integers that are smaller than a register as */
    ffi_arg raw;
    ffi_sarg sraw;
};

/* A number : what a conversion to a number of JS gives, wrapped to the size of the type */
static bool ToCNumber(v8::Isolate *cx, v8::Local<v8::Value> value, JSCType::Kind kind, CValue *out)
{
    switch (kind) {
        case JSCType::kBool:
            out->u8 = JSUtils::ToBoolean(cx, value) ? 1 : 0;
            return true;
        case JSCType::kFloat:
        case JSCType::kDouble: {
            double number;

            if (!JSUtils::ToNumber(cx, value, &number)) {
                return false;
            }

            if (kind == JSCType::kFloat) {
                out->f = static_cast<float>(number);
            } else {
                out->d = number;
            }

            return true;
        }
        case JSCType::kInt64:
            return JSUtils::ToInt64(cx, value, &out->i64);
        case JSCType::kUint64:
            return JSUtils::ToUint64(cx, value, &out->u64);
        default: {
            int32_t number;

            if (value->IsInt32()) {
                number = value.As<v8::Int32>()->Value();
            } else if (!JSUtils::ToInt32(cx, value, &number)) {
                return false;
            }

            switch (kind) {
                case JSCType::kInt8:
                    out->i8 = static_cast<int8_t>(number);
                    break;
                case JSCType::kUint8:
                    out->u8 = static_cast<uint8_t>(number);
                    break;
                case JSCType::kInt16:
                    out->i16 = static_cast<int16_t>(number);
                    break;
                case JSCType::kUint16:
                    out->u16 = static_cast<uint16_t>(number);
                    break;
                case JSCType::kUint32:
                    out->u32 = static_cast<uint32_t>(number);
                    break;
                default:
                    out->i32 = number;
                    break;
            }

            return true;
        }
    }
}

/*
    A pointer : nothing here runs JS, so the address of what was given
    before stays the one of its bytes until the call. |texts| keeps the
    strings given as text until then.
*/
static bool ToCPointer(v8::Isolate *cx, v8::Local<v8::Value> value, bool text, std::vector<std::string> &texts,
                       void **out)
{
    uint8_t *data;
    size_t length;

    if (value->IsNullOrUndefined()) {
        *out = nullptr;
        return true;
    }

    if (JSUtils::GetBufferData(value, &data, &length)) {
        *out = data;
        return true;
    }

    if (JSCPointer *pointer = JSCPointer::GetInstance(value)) {
        *out = pointer->m_Address;
        return true;
    }

    if (text && value->IsString()) {
        v8::Local<v8::String> str = value.As<v8::String>();
        std::string utf8(str->Utf8Length(cx), '\0');

        str->WriteUtf8(cx, utf8.data(), utf8.size());
        /* Reserved by the caller : the strings before this one don't move */
        texts.push_back(std::move(utf8));
        *out = const_cast<char *>(texts.back().c_str());

        return true;
    }

    return false;
}

void JSCFunction::Call(const v8::FunctionCallbackInfo<v8::Value> &info)
{
    static const size_t kInline = 8;

    v8::Isolate *cx       = info.GetIsolate();
    JSCFunction *function = JSCFunction::GetInstance(info.DataV2().As<v8::Value>());

    if (!function) {
        JSUtils::ReportError(cx, "ctypes: not a declared function");
        return;
    }

    if (!function->m_Library || !function->m_Library->m_Handle) {
        JSUtils::ReportError(cx, "ctypes: the library of %s() was closed", function->m_Name.c_str());
        return;
    }

    size_t count = function->m_Args.size();

    if (static_cast<size_t>(info.Length()) != count) {
        JSUtils::ReportError(cx, "ctypes: %s() takes %zu argument%s", function->m_Name.c_str(), count,
                             count == 1 ? "" : "s");
        return;
    }

    CValue inlineValues[kInline];
    void *inlinePointers[kInline];
    std::vector<CValue> moreValues;
    std::vector<void *> morePointers;
    CValue *values  = inlineValues;
    void **pointers = inlinePointers;
    std::vector<std::string> texts;

    if (count > kInline) {
        moreValues.resize(count);
        morePointers.resize(count);
        values   = moreValues.data();
        pointers = morePointers.data();
    }

    /* The numbers first : converting one can run JS (valueOf()), which can do anything to a buffer */
    for (size_t i = 0; i < count; i++) {
        pointers[i] = &values[i];

        if (function->m_Args[i].kind != JSCType::kPointer
            && !ToCNumber(cx, info[static_cast<int>(i)], function->m_Args[i].kind, &values[i])) {
            return;
        }
    }

    texts.reserve(count);

    for (size_t i = 0; i < count; i++) {
        if (function->m_Args[i].kind == JSCType::kPointer
            && !ToCPointer(cx, info[static_cast<int>(i)], function->m_Args[i].text, texts, &values[i].p)) {
            JSUtils::ReportError(cx, "ctypes: the argument %zu of %s() is not a pointer", i + 1,
                                 function->m_Name.c_str());
            return;
        }
    }

    CValue result;

    memset(&result, 0, sizeof(result));

    NIDIUM_FFI_CALL(&function->m_Cif, FFI_FN(function->m_Address), &result,
                    pointers);

    v8::ReturnValue<v8::Value> rval = info.GetReturnValue();

    switch (function->m_Result.kind) {
        case JSCType::kBool:
            rval.Set(static_cast<uint8_t>(result.raw) != 0);
            break;
        case JSCType::kInt8:
            rval.Set(static_cast<int32_t>(static_cast<int8_t>(result.sraw)));
            break;
        case JSCType::kUint8:
            rval.Set(static_cast<uint32_t>(static_cast<uint8_t>(result.raw)));
            break;
        case JSCType::kInt16:
            rval.Set(static_cast<int32_t>(static_cast<int16_t>(result.sraw)));
            break;
        case JSCType::kUint16:
            rval.Set(static_cast<uint32_t>(static_cast<uint16_t>(result.raw)));
            break;
        case JSCType::kInt32:
            rval.Set(static_cast<int32_t>(result.sraw));
            break;
        case JSCType::kUint32:
            rval.Set(static_cast<uint32_t>(result.raw));
            break;
        case JSCType::kInt64:
            rval.Set(static_cast<double>(result.i64));
            break;
        case JSCType::kUint64:
            rval.Set(static_cast<double>(result.u64));
            break;
        case JSCType::kFloat:
            rval.Set(static_cast<double>(result.f));
            break;
        case JSCType::kDouble:
            rval.Set(result.d);
            break;
        case JSCType::kPointer: {
            /* Always an object, also when it's null : isNull() tells */
            v8::Local<v8::Object> obj = JSCPointer::New(cx, result.p, function->m_ResultName);

            if (!obj.IsEmpty()) {
                rval.Set(obj);
            }
            break;
        }
        default:
            break;
    }
}
// }}}

// {{{ Libraries
JSCLibrary::~JSCLibrary()
{
    if (m_Handle) {
        Library::Close(m_Handle);
    }
}

/* declare(name, abi, type of the result, types of the arguments...) */
bool JSCLibrary::JS_declare(v8::Isolate *cx, JSCallArgs &args)
{
    if (!m_Handle) {
        return JSUtils::ReportError(cx, "ctypes: the library was closed");
    }

#ifdef NIDIUM_FFI_RUNTIME
    if (!FFI().loaded) {
        return JSUtils::ReportError(
            cx, "ctypes: libffi isn't there (libffi.so.8, 7 or 6)");
    }
#endif

    if (!args[0]->IsString()) {
        return JSUtils::ReportError(cx, "ctypes: the name of a function is a string");
    }

    JSAutoByteString name(cx, args[0].As<v8::String>());
    JSCType *abi = JSCType::GetInstance(args[1]);

    if (!abi || abi->m_Kind != JSCType::kABI) {
        return JSUtils::ReportError(cx, "ctypes: the second argument of declare() is ctypes.default_abi");
    }

    JSCType *result = TypeOf(cx, args[2], "the type of what is returned");

    if (!result) {
        return false;
    }

    void *address = Library::Symbol(m_Handle, name.ptr());

    if (!address) {
        return JSUtils::ReportError(cx, "ctypes: %s has no function named %s", m_Path.c_str(), name.ptr());
    }

    JSCFunction *function = new JSCFunction();

    function->m_Name       = name.ptr();
    function->m_Address    = address;
    function->m_Result     = { result->m_Kind, result->m_Text };
    function->m_ResultName = result->m_Name;
    function->m_Library    = this;

    for (unsigned i = 3; i < args.length(); i++) {
        JSCType *type = TypeOf(cx, args[i], "the type of an argument");

        if (type && type->m_Kind == JSCType::kVoid) {
            JSUtils::ReportError(cx, "ctypes: an argument can't be void_t");
            type = nullptr;
        }

        if (!type) {
            delete function;
            return false;
        }

        function->m_Args.push_back({ type->m_Kind, type->m_Text });
        function->m_FFIArgs.push_back(type->ffi());
    }

    if (NIDIUM_FFI_PREP_CIF(&function->m_Cif, FFI_DEFAULT_ABI,
                            static_cast<unsigned>(function->m_FFIArgs.size()),
                            result->ffi(), function->m_FFIArgs.data())
        != FFI_OK) {
        delete function;
        return JSUtils::ReportError(cx, "ctypes: %s() can't be called with these types", name.ptr());
    }

    v8::Local<v8::Object> data = JSCFunction::CreateObject(cx, function);
    v8::Local<v8::Function> jsfunction;

    if (data.IsEmpty()) {
        delete function;
        return false;
    }

    function->m_LibraryObject.set(cx, args.thisv().As<v8::Object>());

    if (!v8::Function::New(cx->GetCurrentContext(), JSCFunction::Call, data,
                           static_cast<int>(function->m_Args.size()), v8::ConstructorBehavior::kThrow)
             .ToLocal(&jsfunction)) {
        return false;
    }

    jsfunction->SetName(args[0].As<v8::String>());
    args.rval().setObject(jsfunction);

    return true;
}

/* Its functions throw from then on */
bool JSCLibrary::JS_close(v8::Isolate *cx, JSCallArgs &args)
{
    if (m_Handle) {
        Library::Close(m_Handle);
        m_Handle = nullptr;
    }

    return true;
}

JSFunctionSpec *JSCLibrary::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSCLibrary, declare, 3),
        CLASSMAPPER_FN(JSCLibrary, close, 0),
        JS_FS_END
    };

    return funcs;
}

/* ctypes.open(path) : a name is looked for as the system does (dlopen()) */
static void Open(const v8::FunctionCallbackInfo<v8::Value> &info)
{
    v8::Isolate *cx = info.GetIsolate();

    if (info.Length() < 1 || !info[0]->IsString()) {
        JSUtils::ReportError(cx, "ctypes: open() takes the path of a library");
        return;
    }

    JSAutoByteString path(cx, info[0].As<v8::String>());
    std::string reason;
    void *handle = Library::Open(path.ptr(), &reason);

    if (!handle) {
        JSUtils::ReportError(cx, "ctypes: couldn't open library %s: %s", path.ptr(), reason.c_str());
        return;
    }

    JSCLibrary *library       = new JSCLibrary(handle, path.ptr());
    v8::Local<v8::Object> obj = JSCLibrary::CreateObject(cx, library);

    if (obj.IsEmpty()) {
        delete library;
        return;
    }

    info.GetReturnValue().Set(obj);
}
// }}}

// {{{ Registration
static bool DefineType(v8::Isolate *cx, v8::Local<v8::Object> ctypes, const char *name, JSCType::Kind kind,
                       bool text)
{
    JSCType *type             = new JSCType(kind, name, text);
    v8::Local<v8::Object> obj = JSCType::CreateObject(cx, type);

    if (obj.IsEmpty()) {
        delete type;
        return false;
    }

    return JSUtils::DefineProperty(cx, ctypes, name, obj, JSPROP_ENUMERATE | JSPROP_READONLY | JSPROP_PERMANENT);
}

void JSCTypes::RegisterObject(v8::Isolate *cx)
{
    v8::HandleScope scope(cx);
    v8::Local<v8::Object> global = cx->GetCurrentContext()->Global();
    v8::Local<v8::Object> ctypes = JSUtils::NewObject(cx);
    /* The classes that have no name for JS */
    v8::Local<v8::Object> hidden = JSUtils::NewObject(cx);

    JSCType::ExposeClass(cx, "CType", 0, JSCType::kJSTracer_ExposeFlag, ctypes);
    JSCPointer::ExposeClass(cx, "CData", 0, JSCPointer::kJSTracer_ExposeFlag, ctypes);
    JSCLibrary::ExposeClass(cx, "Library", 0, JSCLibrary::kEmpty_ExposeFlag, hidden);
    JSCFunction::ExposeClass(cx, "CFunction", 0, JSCFunction::kJSTracer_ExposeFlag, hidden);

    for (const auto &type : g_Types) {
        if (!DefineType(cx, ctypes, type.name, type.kind, type.text)) {
            return;
        }
    }

    if (!DefineType(cx, ctypes, "voidptr_t", JSCType::kPointer, false)
        || !DefineType(cx, ctypes, "default_abi", JSCType::kABI, false)
        || !JSUtils::DefineFunction(cx, ctypes, "open", Open, 1)) {
        return;
    }

    JSUtils::DefineProperty(cx, global, "ctypes", ctypes, JSPROP_READONLY | JSPROP_PERMANENT);
}
// }}}

} // namespace Binding
} // namespace Nidium
