/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    WebGPU, on Dawn.

    The classes, their methods and the conversions of their dictionaries are
    generated when nidium is built (tools/webgpu/generate.py), from the IDL of
    the specification and from dawn.json : JSWebGPUGenerated.h/.cpp, in the
    build directory. This file has what they are made with (see
    JSWebGPURuntime.h) and what can't be generated, because JS and Dawn
    don't have it the same way (tools/webgpu/rules.py names each of them) :

    - what returns a Promise : Dawn calls back when it's told to look
      (Events), from a timer that only runs while something is awaited
    - the memory of a mapped buffer : ArrayBuffers over the memory of Dawn,
      detached by unmap()
    - the members that are a union in JS and several members in Dawn
*/

#include "Binding/JSWebGPU.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>

#include <js/Array.h>
#include <js/ArrayBuffer.h>
#include <js/CharacterEncoding.h>
#include <js/ForOfIterator.h>
#include <js/MapAndSet.h>
#include <js/Promise.h>
#include <js/SharedArrayBuffer.h>
#include <js/experimental/TypedData.h>

#include <ape_events_loop.h>
#include <ape_timers_next.h>

#include "include/core/SkImage.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkSurface.h"

#include "Binding/JSCanvas.h"
#include "Binding/JSCanvas2DContext.h"
#include "Binding/JSGlobal.h"
#include "Binding/JSImage.h"
#include "Binding/JSWebGPUCanvas.h"
#include "Binding/JSWebGPUGenerated.h"
#include "Binding/JSWebGPUScript.h"
#include "Binding/NidiumJS.h"
#include "Binding/ThreadLocalContext.h"
#include "Graphics/CanvasHandler.h"
#include "Graphics/Canvas3DContext.h"
#include "Graphics/Image.h"
#include "Graphics/SkiaContext.h"

namespace Nidium {
namespace Binding {
namespace WebGPU {

// {{{ Errors
static std::string Format(const char *format, va_list args)
{
    char text[512];

    vsnprintf(text, sizeof(text), format, args);

    return text;
}

bool Throw(Scratch &s, const char *format, ...)
{
    va_list args;

    va_start(args, format);
    std::string message = std::string(s.where) + ": " + Format(format, args);
    va_end(args);

    return JSUtils::ThrowTypeError(s.cx, message.c_str());
}

bool Required(Scratch &s, const char *what)
{
    return Throw(s, "%s is required", what);
}

bool NotSupported(Scratch &s, const char *what)
{
    return Throw(s, "%s is not supported", what);
}

bool BadLength(Scratch &s, const char *what, size_t length)
{
    return Throw(s, "%s can't have %zu values", what, length);
}

/* An exception of the DOM (a TypeError when the DOM isn't loaded) */
static bool ThrowDOM(Scratch &s, const char *name, const char *format, ...)
{
    va_list args;

    va_start(args, format);
    std::string message = std::string(s.where) + ": " + Format(format, args);
    va_end(args);

    return JSGlobal::ThrowDOMException(s.cx, name, message.c_str());
}
// }}}

// {{{ Values
bool ToIntegerNumber(Scratch &s, JS::HandleValue v, double *out, const char *what, IntMode mode, double min,
                     double max)
{
    double number;

    if (!JS::ToNumber(s.cx, v, &number)) {
        return false;
    }

    if (mode == kEnforceRange) {
        if (!std::isfinite(number)) {
            return Throw(s, "%s is not a finite number", what);
        }

        number = std::trunc(number);

        if (number < min || number > max) {
            return Throw(s, "%s is out of range", what);
        }
    } else {
        /* kClamp : the closest integer of the type, halves to the even one */
        if (std::isnan(number)) {
            number = 0;
        }

        number = std::nearbyint(std::min(std::max(number, min), max));
    }

    /* Not -0 */
    *out = number + 0.0;

    return true;
}

bool ToFloat(Scratch &s, JS::HandleValue v, double *out, const char *what, bool restricted)
{
    if (!JS::ToNumber(s.cx, v, out)) {
        return false;
    }

    if (restricted && !std::isfinite(*out)) {
        return Throw(s, "%s is not a finite number", what);
    }

    return true;
}

bool ToFloat(Scratch &s, JS::HandleValue v, float *out, const char *what, bool restricted)
{
    double number;

    if (!ToFloat(s, v, &number, what, restricted)) {
        return false;
    }

    *out = static_cast<float>(number);

    if (restricted && !std::isfinite(*out)) {
        return Throw(s, "%s is out of range", what);
    }

    return true;
}

bool ToStringView(Scratch &s, JS::HandleValue v, WGPUStringView *out)
{
    JS::RootedString str(s.cx, JS::ToString(s.cx, v));

    if (!str) {
        return false;
    }

    JSLinearString *linear = JS_EnsureLinearString(s.cx, str);

    if (!linear) {
        return false;
    }

    size_t length = JS::GetDeflatedUTF8StringLength(linear);
    char *data    = s.alloc<char>(length + 1);

    JS::DeflateStringToUTF8Buffer(linear, mozilla::Span<char>(data, length));

    out->data   = data;
    out->length = length;

    return true;
}

bool FindEnum(Scratch &s, JS::HandleValue v, const EnumName *names, size_t count, uint32_t *out,
              const char *what, const char *type)
{
    JS::RootedString str(s.cx, JS::ToString(s.cx, v));

    if (!str) {
        return false;
    }

    JSLinearString *linear = JS_EnsureLinearString(s.cx, str);

    if (!linear) {
        return false;
    }

    /* No name is that long : what is cut matches none */
    char name[80];
    size_t length = JS::DeflateStringToUTF8Buffer(linear, mozilla::Span<char>(name, sizeof(name) - 1));

    name[length] = '\0';

    if (JS::GetLinearStringLength(linear) < sizeof(name) - 1) {
        size_t low = 0, high = count;

        while (low < high) {
            size_t middle = (low + high) / 2;
            int order     = strcmp(name, names[middle].name);

            if (order == 0) {
                *out = names[middle].value;
                return true;
            }

            if (order < 0) {
                high = middle;
            } else {
                low = middle + 1;
            }
        }
    }

    return Throw(s, "%s: '%s' is not a valid %s", what, name, type);
}

bool ToDictionary(Scratch &s, JS::HandleValue v, JS::MutableHandleObject obj, const char *what)
{
    if (v.isNullOrUndefined()) {
        obj.set(nullptr);
        return true;
    }

    if (!v.isObject()) {
        return Throw(s, "%s is not an object", what);
    }

    obj.set(&v.toObject());

    return true;
}

bool GetMember(Scratch &s, JS::HandleObject obj, const char *name, JS::MutableHandleValue out)
{
    if (!obj) {
        out.setUndefined();
        return true;
    }

    return JS_GetProperty(s.cx, obj, name, out);
}

bool ToOptionalSequence(Scratch &s, JS::HandleValue v, JS::MutableHandleValueVector items, bool *iterable,
                        const char *what)
{
    JSContext *cx = s.cx;
    JS::RootedValue item(cx);
    bool isArray;

    *iterable = false;

    if (!v.isObject()) {
        return true;
    }

    if (!JS::IsArrayObject(cx, v, &isArray)) {
        return false;
    }

    if (isArray) {
        /* What nearly everything gives : read without its iterator */
        JS::RootedObject array(cx, &v.toObject());
        uint32_t length;

        if (!JS::GetArrayLength(cx, array, &length) || !items.reserve(length)) {
            return false;
        }

        for (uint32_t i = 0; i < length; i++) {
            if (!JS_GetElement(cx, array, i, &item)) {
                return false;
            }

            items.infallibleAppend(item);
        }

        *iterable = true;

        return true;
    }

    JS::ForOfIterator iterator(cx);

    if (!iterator.init(v, JS::ForOfIterator::AllowNonIterable)) {
        return false;
    }

    if (!iterator.valueIsIterable()) {
        return true;
    }

    while (true) {
        bool done;

        if (!iterator.next(&item, &done)) {
            return false;
        }

        if (done) {
            break;
        }

        if (!items.append(item)) {
            return false;
        }
    }

    *iterable = true;

    return true;
}

bool ToSequence(Scratch &s, JS::HandleValue v, JS::MutableHandleValueVector items, const char *what)
{
    bool iterable;

    if (!ToOptionalSequence(s, v, items, &iterable, what)) {
        return false;
    }

    if (!iterable) {
        return Throw(s, "%s is not a list", what);
    }

    return true;
}

bool ToTextureView(Scratch &s, JS::HandleValue v, WGPUTextureView *out, const char *what)
{
    if (v.isObject()) {
        JSObject *obj = &v.toObject();

        if (JSGPUTextureView *view = JSGPUTextureView::GetInstance(obj)) {
            *out = view->handle();

            return s.keep(obj);
        }

        if (JSGPUTexture *texture = JSGPUTexture::GetInstance(obj)) {
            WGPUTextureView view = wgpuTextureCreateView(texture->handle(), nullptr);

            s.later([view]() { wgpuTextureViewRelease(view); });
            *out = view;

            return true;
        }
    }

    return Throw(s, "%s is neither a GPUTextureView nor a GPUTexture", what);
}

bool ToPipelineLayout(Scratch &s, JS::HandleValue v, WGPUPipelineLayout *out, const char *what)
{
    if (v.isString()) {
        bool isAuto;

        if (!JS_StringEqualsAscii(s.cx, v.toString(), "auto", &isAuto)) {
            return false;
        }

        if (isAuto) {
            *out = nullptr;
            return true;
        }
    }

    if (v.isObject()) {
        return ToHandle<JSGPUPipelineLayout>(s, v, out, what, false);
    }

    return Throw(s, "%s is neither a GPUPipelineLayout nor \"auto\"", what);
}

/* False for what has no bytes : nothing is thrown, the caller can't while it holds |nogc| */
static bool BytesOf(JSObject *obj, uint8_t **data, size_t *length, size_t *elementSize,
                    const JS::AutoRequireNoGC &nogc)
{
    bool shared;

    *elementSize = 1;

    if (JS_IsArrayBufferViewObject(obj)) {
        *data   = static_cast<uint8_t *>(JS_GetArrayBufferViewData(obj, &shared, nogc));
        *length = JS_GetArrayBufferViewByteLength(obj);

        if (JS_IsTypedArrayObject(obj)) {
            *elementSize = JS::Scalar::byteSize(JS_GetArrayBufferViewType(obj));
        }

        return true;
    }

    if (JS::IsArrayBufferObject(obj)) {
        JS::GetArrayBufferLengthAndData(obj, length, &shared, data);
        return true;
    }

    if (JS::IsSharedArrayBufferObject(obj)) {
        JS::GetSharedArrayBufferLengthAndData(obj, length, &shared, data);
        return true;
    }

    return false;
}

bool GetBytes(Scratch &s, JS::HandleValue v, uint8_t **data, size_t *length, size_t *elementSize,
              const char *what, const JS::AutoRequireNoGC &nogc)
{
    return v.isObject() && BytesOf(&v.toObject(), data, length, elementSize, nogc);
}

/*
    The part of some data a call names, as writeBuffer() does : an offset and
    a size counted in elements of a typed array, in bytes otherwise.
    Converts its two numbers first : |nogc| can't be held meanwhile.
*/
struct DataRange {
    uint64_t offset = 0;
    uint64_t size   = 0;
    bool hasSize    = false;

    bool convert(Scratch &s, JS::HandleValue offsetValue, JS::HandleValue sizeValue)
    {
        if (!offsetValue.isUndefined() && !ToInt(s, offsetValue, &offset, "dataOffset", kEnforceRange)) {
            return false;
        }

        if (!sizeValue.isUndefined()) {
            hasSize = true;

            return ToInt(s, sizeValue, &size, "size", kEnforceRange);
        }

        return true;
    }

    /* False when the data isn't one, or isn't that long */
    bool resolve(JS::HandleValue v, uint8_t **data, size_t *length, bool *isData,
                 const JS::AutoRequireNoGC &nogc) const
    {
        uint8_t *bytes;
        size_t byteLength, elementSize;

        *isData = v.isObject() && BytesOf(&v.toObject(), &bytes, &byteLength, &elementSize, nogc);

        if (!*isData) {
            return false;
        }

        uint64_t count = byteLength / elementSize;

        if (offset > count || (hasSize && size > count - offset)) {
            return false;
        }

        *data   = bytes + offset * elementSize;
        *length = (hasSize ? size : count - offset) * elementSize;

        return true;
    }
};

bool ReturnEnum(JSContext *cx, JS::MutableHandleValue vp, const char *name)
{
    if (!name) {
        vp.setUndefined();
        return true;
    }

    JSString *str = JS_NewStringCopyZ(cx, name);

    if (!str) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool DefineConstants(JSContext *cx, const char *name, const NamedNumber *constants, size_t count)
{
    JS::RootedObject global(cx, JS::CurrentGlobalOrNull(cx));
    JS::RootedObject obj(cx, JS_NewPlainObject(cx));

    if (!obj) {
        return false;
    }

    for (size_t i = 0; i < count; i++) {
        if (!JS_DefineProperty(cx, obj, constants[i].name, constants[i].value,
                               JSPROP_ENUMERATE | JSPROP_READONLY | JSPROP_PERMANENT)) {
            return false;
        }
    }

    return JS_DefineProperty(cx, global, name, obj, 0);
}

static std::string Text(WGPUStringView view)
{
    if (!view.data) {
        return std::string();
    }

    return std::string(view.data, view.length == WGPU_STRLEN ? strlen(view.data) : view.length);
}

static bool SetString(JSContext *cx, JS::HandleObject obj, const char *name, const std::string &text)
{
    JS::RootedString str(cx, JSUtils::NewString(cx, text.c_str(), text.size()));

    return str && JS_DefineProperty(cx, obj, name, str, JSPROP_ENUMERATE);
}

static bool SetNumber(JSContext *cx, JS::HandleObject obj, const char *name, double number)
{
    return JS_DefineProperty(cx, obj, name, number, JSPROP_ENUMERATE);
}
// }}}

// {{{ Events
struct UncapturedError {
    DeviceLink *link;
    WGPUErrorType type;
    std::string message;
};

static WGPUInstance g_Instance = nullptr;
/* The GPU object of the main context, which lives as long as it */
static JSGPU *g_GPU = nullptr;

InstanceState::~InstanceState()
{
    if (g_GPU && static_cast<InstanceState *>(g_GPU) == this) {
        g_GPU = nullptr;
    }
}
static pthread_t g_Thread;
static int g_Waiting     = 0;
static bool g_Timer      = false;
static bool g_Processing = false;
/* Set by any thread */
static std::atomic<bool> g_Kicked{false};
static std::mutex g_ErrorsLock;
static std::vector<UncapturedError> g_Errors;
/* The loop, and the buffers other threads leave it to release (see Buffer_ReleaseRange()) */
static ape_global *g_Net = nullptr;
static std::mutex g_OrphansLock;
static std::vector<WGPUBuffer> g_Orphans;

static void Events_Wakeup(ape_global *ape, void *arg)
{
    std::vector<WGPUBuffer> orphans;

    {
        std::lock_guard<std::mutex> lock(g_OrphansLock);
        orphans.swap(g_Orphans);
    }

    for (WGPUBuffer buffer : orphans) {
        wgpuBufferRelease(buffer);
    }
}

WGPUInstance Events::Instance()
{
    if (!g_Instance) {
        WGPUInstanceDescriptor descriptor = WGPU_INSTANCE_DESCRIPTOR_INIT;
        /* What a canvas waits for when it shows what was drawn (GPUSwapChain::present()) */
        static const WGPUInstanceFeatureName features[] = { WGPUInstanceFeatureName_TimedWaitAny };

        descriptor.requiredFeatureCount = 1;
        descriptor.requiredFeatures     = features;

        g_Instance = wgpuCreateInstance(&descriptor);
    }

    return g_Instance;
}

WGPUInstance Events::InstanceIfAny()
{
    return g_Instance;
}

static int Events_Timer(void *arg)
{
    /* What runs during Process() can ask for another round : a promise that settles runs JS */
    g_Kicked = false;

    Events::Process();

    if (g_Waiting > 0 || g_Kicked) {
        return 1;
    }

    g_Timer = false;

    return 0;
}

void Events::Kick()
{
    g_Kicked = true;

    if (g_Timer || !pthread_equal(pthread_self(), g_Thread)) {
        return;
    }

    g_Timer = true;

    /* Every millisecond : what is awaited is often there at the first or the second */
    APE_timer_create(NidiumJS::GetNet(), 1, Events_Timer, nullptr);
}

void Events::Wait()
{
    g_Waiting++;
    Kick();
}

void Events::Done()
{
    g_Waiting--;
}

/* The JS functions of JSWebGPUScript.h */
static bool CallHook(JSContext *cx, const char *name, const JS::HandleValueArray &params,
                     JS::MutableHandleValue rval)
{
    if (!g_GPU || !g_GPU->m_Hooks) {
        JS_ReportErrorUTF8(cx, "WebGPU isn't available anymore");
        return false;
    }

    JS::RootedObject hooks(cx, g_GPU->m_Hooks);
    JS::RootedValue function(cx);

    return JS_GetProperty(cx, hooks, name, &function)
           && JSUtils::CallFunctionValue(cx, hooks, function, params, rval);
}

void Events::Process()
{
    if (!g_Instance || g_Processing || !g_GPU) {
        return;
    }

    JSContext *cx = g_GPU->getJSContext();
    /* The callbacks settle promises : their reactions run when this one ends */
    JSAutoEntry entry(cx);

    g_Processing = true;
    {
        NIDIUM_PROFILE_SCOPE("WebGPU: events (wgpuInstanceProcessEvents)");
        wgpuInstanceProcessEvents(g_Instance);
    }
    g_Processing = false;

    std::vector<UncapturedError> errors;

    {
        std::lock_guard<std::mutex> lock(g_ErrorsLock);
        errors.swap(g_Errors);
    }

    for (auto &error : errors) {
        JSGPUDevice *device = error.link->device;
        JS::RootedObject obj(cx, device ? device->getJSObject() : nullptr);

        if (obj) {
            JS::RootedValueArray<3> params(cx);
            JS::RootedValue rval(cx);
            JS::RootedString message(cx, JSUtils::NewString(cx, error.message.c_str(), error.message.size()));

            if (message) {
                params[0].setObject(*obj);
                params[1].setInt32(error.type);
                params[2].setString(message);

                CallHook(cx, "uncaptured", params, &rval);
            }

            JSUtils::ReportPendingException(cx);
        }

        error.link->release();
    }
}

/*
    What a promise waits for : given to Dawn with the callback, which always
    ends up called, and deletes it.
*/
struct Request {
    Request(JSContext *cx, JS::HandleObject promise, JSObject *kept = nullptr)
        : cx(cx), promise(cx, promise), kept(cx, kept)
    {
        Events::Wait();
    }

    ~Request()
    {
        Events::Done();
    }

    void resolve(JS::HandleValue value)
    {
        JS::ResolvePromise(cx, promise, value);
    }

    void resolveUndefined()
    {
        resolve(JS::UndefinedHandleValue);
    }

    /* Null : rejected with the exception that made it so */
    void resolveObject(JSObject *obj)
    {
        if (!obj) {
            rejectPending();
            return;
        }

        JS::RootedValue value(cx, JS::ObjectValue(*obj));

        resolve(value);
    }

    void rejectPending()
    {
        JS::RootedValue exception(cx);

        if (!JS_GetPendingException(cx, &exception)) {
            exception.setUndefined();
        }

        JS_ClearPendingException(cx);
        JS::RejectPromise(cx, promise, exception);
    }

    void reject(const char *name, WGPUStringView message)
    {
        JSGlobal::ThrowDOMException(cx, name, Text(message).c_str());
        rejectPending();
    }

    void setLabel(WGPUStringView text)
    {
        labelText = Text(text);
        label     = { labelText.data(), labelText.size() };
    }

    JSContext *cx;
    JS::PersistentRootedObject promise;
    /* What has to live until then */
    JS::PersistentRootedObject kept;
    /* The label of what is being made */
    std::string labelText;
    WGPUStringView label = WGPU_STRING_VIEW_INIT;
};

/* A promise rejected with the exception that is pending, as what a method that returns one gives */
static bool ReturnRejected(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedValue exception(cx);

    if (!JS_GetPendingException(cx, &exception)) {
        return false;
    }

    JS_ClearPendingException(cx);

    JS::RootedObject promise(cx, JS::NewPromiseObject(cx, nullptr));

    if (!promise || !JS::RejectPromise(cx, promise, exception)) {
        return false;
    }

    args.rval().setObject(*promise);

    return true;
}

template <typename Info>
static Info CallbackInfo(Info info, Request *request, void *more = nullptr)
{
    info.mode      = WGPUCallbackMode_AllowProcessEvents;
    info.userdata1 = request;
    info.userdata2 = more;

    return info;
}
// }}}

// {{{ Objects made from structures
static JSObject *FeaturesToJS(JSContext *cx, const WGPUSupportedFeatures &features)
{
    JS::RootedObject set(cx, JS::NewSetObject(cx));
    JS::RootedValue value(cx);

    if (!set) {
        return nullptr;
    }

    for (size_t i = 0; i < features.featureCount; i++) {
        /* The ones of Dawn alone have no name */
        const char *name = FromEnum(features.features[i]);

        if (!name) {
            continue;
        }

        JSString *str = JS_NewStringCopyZ(cx, name);

        if (!str) {
            return nullptr;
        }

        value.setString(str);

        if (!JS::SetAdd(cx, set, value)) {
            return nullptr;
        }
    }

    return set;
}

static JSObject *AdapterInfoToJS(JSContext *cx, const WGPUAdapterInfo &info)
{
    JS::RootedObject obj(cx, JS_NewPlainObject(cx));

    if (!obj || !SetString(cx, obj, "vendor", Text(info.vendor))
        || !SetString(cx, obj, "architecture", Text(info.architecture))
        || !SetString(cx, obj, "device", Text(info.device))
        || !SetString(cx, obj, "description", Text(info.description))
        || !SetNumber(cx, obj, "subgroupMinSize", info.subgroupMinSize)
        || !SetNumber(cx, obj, "subgroupMaxSize", info.subgroupMaxSize)
        || !JS_DefineProperty(cx, obj, "isFallbackAdapter",
                              info.adapterType == WGPUAdapterType_CPU ? JS::TrueHandleValue : JS::FalseHandleValue,
                              JSPROP_ENUMERATE)) {
        return nullptr;
    }

    return obj;
}

/* What a getter that always gives the same object returns : made the first time */
template <typename Make>
static bool Cached(JSContext *cx, JS::Heap<JSObject *> &cache, JS::MutableHandleValue vp, Make make)
{
    if (!cache) {
        JSObject *obj = make();

        if (!obj) {
            return false;
        }

        cache = obj;
    }

    vp.setObject(*cache);

    return true;
}
// }}}

// {{{ Members of dictionaries
bool Custom_GPUBindGroupEntry_resource(Scratch &s, JS::HandleValue v, WGPUBindGroupEntry *out)
{
    JSContext *cx = s.cx;

    if (!v.isObject()) {
        return Throw(s, "GPUBindGroupEntry.resource is not a resource");
    }

    JS::RootedObject obj(cx, &v.toObject());

    if (JSGPUSampler *sampler = JSGPUSampler::GetInstance(obj)) {
        out->sampler = sampler->handle();

        return s.keep(obj);
    }

    if (JSGPUTextureView::InstanceOf(obj) || JSGPUTexture::InstanceOf(obj)) {
        return ToTextureView(s, v, &out->textureView, "GPUBindGroupEntry.resource");
    }

    if (JSGPUBuffer *buffer = JSGPUBuffer::GetInstance(obj)) {
        /* All of it */
        out->buffer = buffer->handle();

        return s.keep(obj);
    }

    if (JSGPUExternalTexture::InstanceOf(obj)) {
        return NotSupported(s, "a GPUExternalTexture");
    }

    /* A GPUBufferBinding */
    JS::RootedValue m(cx);

    if (!JS_GetProperty(cx, obj, "buffer", &m)) {
        return false;
    }

    if (m.isUndefined()) {
        return Throw(s, "GPUBindGroupEntry.resource is not a resource");
    }

    if (!ToHandle<JSGPUBuffer>(s, m, &out->buffer, "GPUBufferBinding.buffer", false)
        || !JS_GetProperty(cx, obj, "offset", &m)) {
        return false;
    }

    if (!m.isUndefined() && !ToInt(s, m, &out->offset, "GPUBufferBinding.offset", kEnforceRange)) {
        return false;
    }

    if (!JS_GetProperty(cx, obj, "size", &m)) {
        return false;
    }

    if (!m.isUndefined() && !ToInt(s, m, &out->size, "GPUBufferBinding.size", kEnforceRange)) {
        return false;
    }

    return true;
}

/* The properties of an object that is a record : names and values */
template <typename Each>
static bool ForEachEntry(Scratch &s, JS::HandleValue v, const char *what, Each each)
{
    JSContext *cx = s.cx;

    if (!v.isObject()) {
        return Throw(s, "%s is not an object", what);
    }

    JS::RootedObject obj(cx, &v.toObject());
    JS::Rooted<JS::IdVector> ids(cx, JS::IdVector(cx));
    JS::RootedValue key(cx);
    JS::RootedValue value(cx);
    JS::RootedId id(cx);

    if (!JS_Enumerate(cx, obj, &ids)) {
        return false;
    }

    for (size_t i = 0; i < ids.length(); i++) {
        id = ids[i];

        if (!JS_IdToValue(cx, id, &key) || !JS_GetPropertyById(cx, obj, id, &value) || !each(key, value)) {
            return false;
        }
    }

    return true;
}

template <typename T>
static bool Constants(Scratch &s, JS::HandleValue v, T *out)
{
    std::vector<WGPUConstantEntry> entries;

    if (!ForEachEntry(s, v, "GPUProgrammableStage.constants", [&](JS::HandleValue key, JS::HandleValue value) {
            WGPUConstantEntry entry = WGPU_CONSTANT_ENTRY_INIT;

            if (!ToStringView(s, key, &entry.key)
                || !ToFloat(s, value, &entry.value, "GPUProgrammableStage.constants", false)) {
                return false;
            }

            entries.push_back(entry);

            return true;
        })) {
        return false;
    }

    WGPUConstantEntry *list = s.alloc<WGPUConstantEntry>(entries.size());

    std::copy(entries.begin(), entries.end(), list);

    out->constants     = list;
    out->constantCount = entries.size();

    return true;
}

bool Custom_GPUProgrammableStage_constants(Scratch &s, JS::HandleValue v, WGPUComputeState *out)
{
    return Constants(s, v, out);
}

bool Custom_GPUProgrammableStage_constants(Scratch &s, JS::HandleValue v, WGPUVertexState *out)
{
    return Constants(s, v, out);
}

bool Custom_GPUProgrammableStage_constants(Scratch &s, JS::HandleValue v, WGPUFragmentState *out)
{
    return Constants(s, v, out);
}

bool Custom_GPUShaderModuleDescriptor_code(Scratch &s, JS::HandleValue v, WGPUShaderModuleDescriptor *out)
{
    WGPUShaderSourceWGSL *source = s.alloc<WGPUShaderSourceWGSL>();

    *source = WGPU_SHADER_SOURCE_WGSL_INIT;

    if (!ToStringView(s, v, &source->code)) {
        return false;
    }

    out->nextInChain = &source->chain;

    return true;
}

bool Custom_GPUDeviceDescriptor_requiredLimits(Scratch &s, JS::HandleValue v, WGPUDeviceDescriptor *out)
{
    WGPULimits *limits = s.alloc<WGPULimits>();

    *limits = WGPU_LIMITS_INIT;

    if (!ForEachEntry(s, v, "GPUDeviceDescriptor.requiredLimits", [&](JS::HandleValue key, JS::HandleValue value) {
            WGPUStringView name;
            uint64_t number;

            /* A limit that is undefined is one that isn't asked */
            if (value.isUndefined()) {
                return true;
            }

            if (!ToStringView(s, key, &name) || !ToInt(s, value, &number, name.data, kEnforceRange)) {
                return false;
            }

            if (!SetLimit(limits, name.data, number)) {
                return ThrowDOM(s, "OperationError", "'%s' is not a limit", name.data);
            }

            return true;
        })) {
        return false;
    }

    out->requiredLimits = limits;

    return true;
}

bool Custom_GPURequestAdapterOptions_featureLevel(Scratch &s, JS::HandleValue v, WGPURequestAdapterOptions *out)
{
    static const EnumName names[] = {
        { "compatibility", WGPUFeatureLevel_Compatibility },
        { "core", WGPUFeatureLevel_Core },
    };
    uint32_t level;

    if (!FindEnum(s, v, names, 2, &level, "GPURequestAdapterOptions.featureLevel", "feature level")) {
        return false;
    }

    out->featureLevel = static_cast<WGPUFeatureLevel>(level);

    return true;
}

bool Custom_GPURenderPassDescriptor_maxDrawCount(Scratch &s, JS::HandleValue v, WGPURenderPassDescriptor *out)
{
    WGPURenderPassMaxDrawCount *count = s.alloc<WGPURenderPassMaxDrawCount>();

    *count = WGPU_RENDER_PASS_MAX_DRAW_COUNT_INIT;

    if (!ToInt(s, v, &count->maxDrawCount, "GPURenderPassDescriptor.maxDrawCount", kEnforceRange)) {
        return false;
    }

    count->chain.next = out->nextInChain;
    out->nextInChain  = &count->chain;

    return true;
}

bool Custom_GPUTextureViewDescriptor_swizzle(Scratch &s, JS::HandleValue v, WGPUTextureViewDescriptor *out)
{
    WGPUStringView text;

    if (!ToStringView(s, v, &text)) {
        return false;
    }

    if (text.length == 4 && memcmp(text.data, "rgba", 4) == 0) {
        /* What a view is without it : the feature isn't needed */
        return true;
    }

    WGPUTextureComponentSwizzleDescriptor *swizzle = s.alloc<WGPUTextureComponentSwizzleDescriptor>();
    WGPUComponentSwizzle *components[4];

    *swizzle      = WGPU_TEXTURE_COMPONENT_SWIZZLE_DESCRIPTOR_INIT;
    components[0] = &swizzle->swizzle.r;
    components[1] = &swizzle->swizzle.g;
    components[2] = &swizzle->swizzle.b;
    components[3] = &swizzle->swizzle.a;

    for (size_t i = 0; i < 4; i++) {
        switch (i < text.length ? text.data[i] : '\0') {
            case 'r': *components[i] = WGPUComponentSwizzle_R; break;
            case 'g': *components[i] = WGPUComponentSwizzle_G; break;
            case 'b': *components[i] = WGPUComponentSwizzle_B; break;
            case 'a': *components[i] = WGPUComponentSwizzle_A; break;
            case '0': *components[i] = WGPUComponentSwizzle_Zero; break;
            case '1': *components[i] = WGPUComponentSwizzle_One; break;
            default:
                return Throw(s, "GPUTextureViewDescriptor.swizzle: '%s' is not four of r, g, b, a, 0 and 1",
                             text.data);
        }
    }

    if (text.length != 4) {
        return Throw(s, "GPUTextureViewDescriptor.swizzle: '%s' is not four of r, g, b, a, 0 and 1", text.data);
    }

    swizzle->chain.next = out->nextInChain;
    out->nextInChain    = &swizzle->chain;

    return true;
}
// }}}

// {{{ GPU
bool JSGPU::JS_requestAdapter(JSContext *cx, JS::CallArgs &args)
{
    Scratch s(cx, "GPU.requestAdapter");
    WGPURequestAdapterOptions options;

    if (!From_GPURequestAdapterOptions(s, args.get(0), &options, "options")) {
        return ReturnRejected(cx, args);
    }

    JS::RootedObject promise(cx, JS::NewPromiseObject(cx, nullptr));

    if (!promise) {
        return false;
    }

    WGPURequestAdapterCallbackInfo info = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;

    info.callback = [](WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView message,
                       void *userdata1, void *userdata2) {
        std::unique_ptr<Request> request(static_cast<Request *>(userdata1));

        if (status == WGPURequestAdapterStatus_Success) {
            request->resolveObject(JSGPUAdapter::New(request->cx, adapter));
        } else if (status != WGPURequestAdapterStatus_CallbackCancelled) {
            /* No adapter is no error */
            request->resolve(JS::NullHandleValue);
        }
    };

    wgpuInstanceRequestAdapter(Events::Instance(), &options, CallbackInfo(info, new Request(cx, promise)));

    args.rval().setObject(*promise);

    return true;
}

bool JSGPU::JS_getPreferredCanvasFormat(JSContext *cx, JS::CallArgs &args)
{
    /* What the surfaces of macOS are */
    return ReturnEnum(cx, args.rval(), FromEnum(WGPUTextureFormat_BGRA8Unorm));
}

bool JSGPU::JSGetter_wgslLanguageFeatures(JSContext *cx, JS::MutableHandleValue vp)
{
    return Cached(cx, m_WGSLFeatures, vp, [cx]() -> JSObject * {
        JS::RootedObject set(cx, JS::NewSetObject(cx));
        JS::RootedValue value(cx);
        WGPUSupportedWGSLLanguageFeatures features = {};

        if (!set) {
            return nullptr;
        }

        wgpuInstanceGetWGSLLanguageFeatures(Events::Instance(), &features);

        for (size_t i = 0; i < features.featureCount; i++) {
            const char *name = WGSLFeatureName(features.features[i]);
            JSString *str    = name ? JS_NewStringCopyZ(cx, name) : nullptr;

            if (!name) {
                continue;
            }

            if (!str) {
                set = nullptr;
                break;
            }

            value.setString(str);

            if (!JS::SetAdd(cx, set, value)) {
                set = nullptr;
                break;
            }
        }

        wgpuSupportedWGSLLanguageFeaturesFreeMembers(features);

        return set;
    });
}
// }}}

// {{{ GPUAdapter
bool JSGPUAdapter::JSGetter_features(JSContext *cx, JS::MutableHandleValue vp)
{
    return Cached(cx, m_Features, vp, [&]() {
        WGPUSupportedFeatures features = {};

        wgpuAdapterGetFeatures(m_Handle, &features);

        JSObject *set = FeaturesToJS(cx, features);

        wgpuSupportedFeaturesFreeMembers(features);

        return set;
    });
}

bool JSGPUAdapter::JSGetter_limits(JSContext *cx, JS::MutableHandleValue vp)
{
    return Cached(cx, m_Limits, vp, [&]() {
        WGPULimits limits = WGPU_LIMITS_INIT;

        wgpuAdapterGetLimits(m_Handle, &limits);

        return LimitsToJS(cx, limits);
    });
}

bool JSGPUAdapter::JSGetter_info(JSContext *cx, JS::MutableHandleValue vp)
{
    return Cached(cx, m_Info, vp, [&]() {
        WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;

        wgpuAdapterGetInfo(m_Handle, &info);

        JSObject *obj = AdapterInfoToJS(cx, info);

        wgpuAdapterInfoFreeMembers(info);

        return obj;
    });
}

static void Device_Lost(WGPUDevice const *device, WGPUDeviceLostReason reason, WGPUStringView message,
                        void *userdata1, void *userdata2)
{
    DeviceLink *link    = static_cast<DeviceLink *>(userdata1);
    JSGPUDevice *native = link->device;

    /* Told once per device, whatever happens to it : also when it could not be made, or isn't anymore */
    if (native && native->getJSObject() && reason != WGPUDeviceLostReason_CallbackCancelled
        && reason != WGPUDeviceLostReason_FailedCreation) {
        JSContext *cx = native->getJSContext();
        JS::RootedObject promise(cx, native->m_Lost);
        JS::RootedObject info(cx, JS_NewPlainObject(cx));
        const char *name = FromEnum(reason);

        if (promise && info && SetString(cx, info, "reason", name ? name : "unknown")
            && SetString(cx, info, "message", Text(message))) {
            JS::RootedValue value(cx, JS::ObjectValue(*info));

            JS::ResolvePromise(cx, promise, value);
        }

        JSUtils::ReportPendingException(cx);
    }

    link->release();
}

static void Device_UncapturedError(WGPUDevice const *device, WGPUErrorType type, WGPUStringView message,
                                   void *userdata1, void *userdata2)
{
    DeviceLink *link = static_cast<DeviceLink *>(userdata1);

    /* Dawn can be in the middle of a call of JS : told from the loop */
    {
        std::lock_guard<std::mutex> lock(g_ErrorsLock);

        link->refs++;
        g_Errors.push_back({ link, type, Text(message) });
    }

    Events::Kick();
}

bool JSGPUAdapter::JS_requestDevice(JSContext *cx, JS::CallArgs &args)
{
    Scratch s(cx, "GPUAdapter.requestDevice");
    WGPUDeviceDescriptor descriptor;

    if (!From_GPUDeviceDescriptor(s, args.get(0), &descriptor, "descriptor")) {
        return ReturnRejected(cx, args);
    }

    JS::RootedObject promise(cx, JS::NewPromiseObject(cx, nullptr));

    if (!promise) {
        return false;
    }

    /*
        What a canvas needs of its device, which aren't features of WebGPU : they have
        no name, so the device doesn't list them.
    */
    {
        size_t wanted           = descriptor.requiredFeatureCount;
        WGPUFeatureName *names = s.alloc<WGPUFeatureName>(wanted + 2);

        for (size_t i = 0; i < wanted; i++) {
            names[i] = descriptor.requiredFeatures[i];
        }

        for (WGPUFeatureName feature : Graphics::GPUSwapChain::kFeatures) {
            if (wgpuAdapterHasFeature(m_Handle, feature)) {
                names[wanted++] = feature;
            }
        }

        descriptor.requiredFeatures     = names;
        descriptor.requiredFeatureCount = wanted;
    }

    /* One reference for who waits for the device (then the device), one for Device_Lost() */
    DeviceLink *link = new DeviceLink();

    link->refs = 2;

    descriptor.deviceLostCallbackInfo.mode          = WGPUCallbackMode_AllowProcessEvents;
    descriptor.deviceLostCallbackInfo.callback      = Device_Lost;
    descriptor.deviceLostCallbackInfo.userdata1     = link;
    descriptor.uncapturedErrorCallbackInfo.callback  = Device_UncapturedError;
    descriptor.uncapturedErrorCallbackInfo.userdata1 = link;

    WGPURequestDeviceCallbackInfo info = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;

    info.callback = [](WGPURequestDeviceStatus status, WGPUDevice device, WGPUStringView message,
                       void *userdata1, void *userdata2) {
        std::unique_ptr<Request> request(static_cast<Request *>(userdata1));
        DeviceLink *link = static_cast<DeviceLink *>(userdata2);
        JSContext *cx    = request->cx;

        if (status != WGPURequestDeviceStatus_Success) {
            if (status != WGPURequestDeviceStatus_CallbackCancelled) {
                request->reject("OperationError", message);
            }

            link->release();

            return;
        }

        JS::RootedObject obj(cx, JSGPUDevice::New(cx, device, &request->label));
        JS::RootedObject lost(cx, JS::NewPromiseObject(cx, nullptr));

        if (!obj || !lost) {
            request->rejectPending();
            link->release();

            return;
        }

        JSGPUDevice *native = JSGPUDevice::GetInstance(obj);

        native->m_Link = link;
        native->m_Lost = lost;
        link->device   = native;

        request->resolveObject(obj);
    };

    Request *request = new Request(cx, promise);

    request->setLabel(descriptor.label);

    wgpuAdapterRequestDevice(m_Handle, &descriptor, CallbackInfo(info, request, link));

    args.rval().setObject(*promise);

    return true;
}
// }}}

// {{{ GPUDevice
bool JSGPUDevice::JSGetter_features(JSContext *cx, JS::MutableHandleValue vp)
{
    return Cached(cx, m_Features, vp, [&]() {
        WGPUSupportedFeatures features = {};

        wgpuDeviceGetFeatures(m_Handle, &features);

        JSObject *set = FeaturesToJS(cx, features);

        wgpuSupportedFeaturesFreeMembers(features);

        return set;
    });
}

bool JSGPUDevice::JSGetter_limits(JSContext *cx, JS::MutableHandleValue vp)
{
    return Cached(cx, m_Limits, vp, [&]() {
        WGPULimits limits = WGPU_LIMITS_INIT;

        wgpuDeviceGetLimits(m_Handle, &limits);

        return LimitsToJS(cx, limits);
    });
}

bool JSGPUDevice::JSGetter_adapterInfo(JSContext *cx, JS::MutableHandleValue vp)
{
    return Cached(cx, m_AdapterInfo, vp, [&]() {
        WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;

        wgpuDeviceGetAdapterInfo(m_Handle, &info);

        JSObject *obj = AdapterInfoToJS(cx, info);

        wgpuAdapterInfoFreeMembers(info);

        return obj;
    });
}

bool JSGPUDevice::JSGetter_queue(JSContext *cx, JS::MutableHandleValue vp)
{
    return Cached(cx, m_Queue, vp, [&]() -> JSObject * {
        JS::RootedObject obj(cx, JSGPUQueue::New(cx, wgpuDeviceGetQueue(m_Handle)));

        if (obj) {
            /* What it needs to make textures */
            wgpuDeviceAddRef(m_Handle);
            JSGPUQueue::GetInstance(obj)->m_Device = m_Handle;
        }

        return obj;
    });
}

bool JSGPUDevice::JSGetter_lost(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setObjectOrNull(m_Lost);

    return true;
}

bool JSGPUDevice::JS_destroy(JSContext *cx, JS::CallArgs &args)
{
    wgpuDeviceDestroy(m_Handle);

    /* Dawn has something to tell (lost), which nothing awaits : it has to be asked */
    Events::Kick();

    return true;
}

bool JSGPUDevice::JS_popErrorScope(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedObject promise(cx, JS::NewPromiseObject(cx, nullptr));

    if (!promise) {
        return false;
    }

    WGPUPopErrorScopeCallbackInfo info = WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;

    info.callback = [](WGPUPopErrorScopeStatus status, WGPUErrorType type, WGPUStringView message,
                       void *userdata1, void *userdata2) {
        std::unique_ptr<Request> request(static_cast<Request *>(userdata1));
        JSContext *cx = request->cx;

        if (status == WGPUPopErrorScopeStatus_CallbackCancelled) {
            return;
        }

        if (status != WGPUPopErrorScopeStatus_Success) {
            /* No scope to pop */
            request->reject("OperationError", message);
            return;
        }

        if (type == WGPUErrorType_NoError) {
            request->resolve(JS::NullHandleValue);
            return;
        }

        std::string text = Text(message);
        JS::RootedValueArray<2> params(cx);
        JS::RootedValue error(cx);
        JS::RootedString str(cx, JSUtils::NewString(cx, text.c_str(), text.size()));

        if (!str) {
            request->rejectPending();
            return;
        }

        params[0].setInt32(type);
        params[1].setString(str);

        if (!CallHook(cx, "error", params, &error)) {
            request->rejectPending();
            return;
        }

        request->resolve(error);
    };

    wgpuDevicePopErrorScope(m_Handle, CallbackInfo(info, new Request(cx, promise)));

    args.rval().setObject(*promise);

    return true;
}

/* The callback of both kinds of pipelines : T is the class of the pipeline */
template <typename T>
static void Device_Pipeline(WGPUCreatePipelineAsyncStatus status, typename T::Handle pipeline,
                            WGPUStringView message, void *userdata1, void *userdata2)
{
    std::unique_ptr<Request> request(static_cast<Request *>(userdata1));
    JSContext *cx = request->cx;

    if (status == WGPUCreatePipelineAsyncStatus_CallbackCancelled) {
        return;
    }

    if (status == WGPUCreatePipelineAsyncStatus_Success) {
        request->resolveObject(T::New(cx, pipeline, &request->label));
        return;
    }

    std::string text = Text(message);
    JS::RootedValueArray<2> params(cx);
    JS::RootedValue error(cx);
    JS::RootedString str(cx, JSUtils::NewString(cx, text.c_str(), text.size()));
    JS::RootedString reason(
        cx, JS_NewStringCopyZ(cx, status == WGPUCreatePipelineAsyncStatus_ValidationError ? "validation"
                                                                                           : "internal"));

    if (!str || !reason) {
        request->rejectPending();
        return;
    }

    params[0].setString(str);
    params[1].setString(reason);

    if (!CallHook(cx, "pipelineError", params, &error)) {
        request->rejectPending();
        return;
    }

    JS::RejectPromise(cx, request->promise, error);
}

bool JSGPUDevice::JS_createComputePipelineAsync(JSContext *cx, JS::CallArgs &args)
{
    Scratch s(cx, "GPUDevice.createComputePipelineAsync");
    WGPUComputePipelineDescriptor descriptor;

    if (!From_GPUComputePipelineDescriptor(s, args.get(0), &descriptor, "descriptor")) {
        return ReturnRejected(cx, args);
    }

    JS::RootedObject promise(cx, JS::NewPromiseObject(cx, nullptr));

    if (!promise) {
        return false;
    }

    WGPUCreateComputePipelineAsyncCallbackInfo info = WGPU_CREATE_COMPUTE_PIPELINE_ASYNC_CALLBACK_INFO_INIT;
    Request *request                                = new Request(cx, promise);

    info.callback = Device_Pipeline<JSGPUComputePipeline>;
    request->setLabel(descriptor.label);

    wgpuDeviceCreateComputePipelineAsync(m_Handle, &descriptor, CallbackInfo(info, request));

    args.rval().setObject(*promise);

    return true;
}

bool JSGPUDevice::JS_createRenderPipelineAsync(JSContext *cx, JS::CallArgs &args)
{
    Scratch s(cx, "GPUDevice.createRenderPipelineAsync");
    WGPURenderPipelineDescriptor descriptor;

    if (!From_GPURenderPipelineDescriptor(s, args.get(0), &descriptor, "descriptor")) {
        return ReturnRejected(cx, args);
    }

    JS::RootedObject promise(cx, JS::NewPromiseObject(cx, nullptr));

    if (!promise) {
        return false;
    }

    WGPUCreateRenderPipelineAsyncCallbackInfo info = WGPU_CREATE_RENDER_PIPELINE_ASYNC_CALLBACK_INFO_INIT;
    Request *request                               = new Request(cx, promise);

    info.callback = Device_Pipeline<JSGPURenderPipeline>;
    request->setLabel(descriptor.label);

    wgpuDeviceCreateRenderPipelineAsync(m_Handle, &descriptor, CallbackInfo(info, request));

    args.rval().setObject(*promise);

    return true;
}
// }}}

// {{{ GPUBuffer
bool JSGPUBuffer::JS_mapAsync(JSContext *cx, JS::CallArgs &args)
{
    Scratch s(cx, "GPUBuffer.mapAsync");
    uint32_t mode;
    uint64_t offset = 0, size = 0;

    if (!ToInt(s, args.get(0), &mode, "mode", kEnforceRange)
        || (args.hasDefined(1) && !ToInt(s, args[1], &offset, "offset", kEnforceRange))
        || (args.hasDefined(2) && !ToInt(s, args[2], &size, "size", kEnforceRange))) {
        return ReturnRejected(cx, args);
    }

    JS::RootedObject promise(cx, JS::NewPromiseObject(cx, nullptr));

    if (!promise) {
        return false;
    }

    WGPUBufferMapCallbackInfo info = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;

    info.callback = [](WGPUMapAsyncStatus status, WGPUStringView message, void *userdata1, void *userdata2) {
        std::unique_ptr<Request> request(static_cast<Request *>(userdata1));

        switch (status) {
            case WGPUMapAsyncStatus_Success:
                request->resolveUndefined();
                break;
            case WGPUMapAsyncStatus_CallbackCancelled:
                break;
            case WGPUMapAsyncStatus_Aborted:
                /* Unmapped or destroyed before it was */
                request->reject("AbortError", message);
                break;
            default:
                request->reject("OperationError", message);
                break;
        }
    };

    /* The buffer lives until then */
    wgpuBufferMapAsync(m_Handle, static_cast<WGPUMapMode>(mode), offset,
                       args.hasDefined(2) ? static_cast<size_t>(size) : WGPU_WHOLE_MAP_SIZE,
                       CallbackInfo(info, new Request(cx, promise, &args.thisv().toObject())));

    args.rval().setObject(*promise);

    return true;
}

/*
    An ArrayBuffer of the memory of a buffer has a reference of it : this memory lives as long
    as it. One that is collected is freed by a thread of the engine, and a device of Dawn
    belongs to one thread : the reference is then released by the loop.
*/
static void Buffer_ReleaseRange(void *contents, void *userData)
{
    WGPUBuffer buffer = static_cast<WGPUBuffer>(userData);

    if (pthread_equal(pthread_self(), g_Thread)) {
        wgpuBufferRelease(buffer);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(g_OrphansLock);
        g_Orphans.push_back(buffer);
    }

    APE_loop_wakeup(g_Net);
}

bool JSGPUBuffer::JS_getMappedRange(JSContext *cx, JS::CallArgs &args)
{
    Scratch s(cx, "GPUBuffer.getMappedRange");
    uint64_t offset = 0, size = 0;

    if ((args.hasDefined(0) && !ToInt(s, args[0], &offset, "offset", kEnforceRange))
        || (args.hasDefined(1) && !ToInt(s, args[1], &size, "size", kEnforceRange))) {
        return false;
    }

    uint64_t whole = wgpuBufferGetSize(m_Handle);

    if (!args.hasDefined(1)) {
        size = offset < whole ? whole - offset : 0;
    }

    /* The one that can be written first : null for a buffer mapped to be read */
    void *data = wgpuBufferGetMappedRange(m_Handle, offset, size);

    if (!data) {
        data = const_cast<void *>(wgpuBufferGetConstMappedRange(m_Handle, offset, size));
    }

    if (!data) {
        return ThrowDOM(s, "OperationError", "the buffer isn't mapped there");
    }

    JS::RootedObject range(cx);

    if (size == 0) {
        range = JS::NewArrayBuffer(cx, 0);
    } else {
        wgpuBufferAddRef(m_Handle);

        range = JS::NewExternalArrayBuffer(
            cx, size,
            mozilla::UniquePtr<void, JS::BufferContentsDeleter>(
                data, JS::BufferContentsDeleter(Buffer_ReleaseRange, m_Handle)));
    }

    if (!range) {
        return false;
    }

    m_Ranges.push_back(JS::Heap<JSObject *>(range));
    args.rval().setObject(*range);

    return true;
}

/* What was given of the memory of the buffer isn't it anymore */
static bool Buffer_DetachRanges(JSContext *cx, BufferState *buffer)
{
    JS::RootedObject range(cx);
    bool ok = true;

    for (auto &heap : buffer->m_Ranges) {
        range = heap;

        if (range && !JS::DetachArrayBuffer(cx, range)) {
            ok = false;
        }
    }

    buffer->m_Ranges.clear();

    return ok;
}

bool JSGPUBuffer::JS_unmap(JSContext *cx, JS::CallArgs &args)
{
    bool ok = Buffer_DetachRanges(cx, this);

    wgpuBufferUnmap(m_Handle);

    return ok;
}

bool JSGPUBuffer::JS_destroy(JSContext *cx, JS::CallArgs &args)
{
    bool ok = Buffer_DetachRanges(cx, this);

    wgpuBufferDestroy(m_Handle);

    return ok;
}
// }}}

// {{{ GPUTexture
bool JSGPUTexture::JSGetter_textureBindingViewDimension(JSContext *cx, JS::MutableHandleValue vp)
{
    /* Of the compatibility mode, which isn't exposed */
    vp.setUndefined();

    return true;
}
// }}}

// {{{ GPUShaderModule
bool JSGPUShaderModule::JS_getCompilationInfo(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedObject promise(cx, JS::NewPromiseObject(cx, nullptr));

    if (!promise) {
        return false;
    }

    WGPUCompilationInfoCallbackInfo info = WGPU_COMPILATION_INFO_CALLBACK_INFO_INIT;

    info.callback = [](WGPUCompilationInfoRequestStatus status, struct WGPUCompilationInfo const *info,
                       void *userdata1, void *userdata2) {
        std::unique_ptr<Request> request(static_cast<Request *>(userdata1));
        JSContext *cx = request->cx;

        if (status != WGPUCompilationInfoRequestStatus_Success || !info) {
            if (status != WGPUCompilationInfoRequestStatus_CallbackCancelled) {
                WGPUStringView message = { "the compilation info isn't available", WGPU_STRLEN };

                request->reject("OperationError", message);
            }

            return;
        }

        JS::RootedObject result(cx, JS_NewPlainObject(cx));
        JS::RootedObject messages(cx, JS::NewArrayObject(cx, info->messageCount));
        JS::RootedObject item(cx);

        if (!result || !messages) {
            request->rejectPending();
            return;
        }

        for (size_t i = 0; i < info->messageCount; i++) {
            const WGPUCompilationMessage &message = info->messages[i];
            const char *type                      = FromEnum(message.type);

            item = JS_NewPlainObject(cx);

            if (!item || !SetString(cx, item, "message", Text(message.message))
                || !SetString(cx, item, "type", type ? type : "error")
                || !SetNumber(cx, item, "lineNum", static_cast<double>(message.lineNum))
                || !SetNumber(cx, item, "linePos", static_cast<double>(message.linePos))
                || !SetNumber(cx, item, "offset", static_cast<double>(message.offset))
                || !SetNumber(cx, item, "length", static_cast<double>(message.length))
                || !JS_DefineElement(cx, messages, i, item, JSPROP_ENUMERATE)) {
                request->rejectPending();
                return;
            }
        }

        if (!JS_FreezeObject(cx, messages)
            || !JS_DefineProperty(cx, result, "messages", messages, JSPROP_ENUMERATE)) {
            request->rejectPending();
            return;
        }

        request->resolveObject(result);
    };

    wgpuShaderModuleGetCompilationInfo(m_Handle, CallbackInfo(info, new Request(cx, promise)));

    args.rval().setObject(*promise);

    return true;
}
// }}}

// {{{ GPUCommandEncoder
bool JSGPUCommandEncoder::JS_copyBufferToBuffer(JSContext *cx, JS::CallArgs &args)
{
    Scratch s(cx, "GPUCommandEncoder.copyBufferToBuffer");
    WGPUBuffer source, destination;
    uint64_t sourceOffset = 0, destinationOffset = 0, size = 0;
    /* (source, destination, size) or (source, sourceOffset, destination, destinationOffset, size) */
    bool whole     = JSGPUBuffer::InstanceOf(args.get(1));
    unsigned sizeAt = whole ? 2 : 4;

    if (!ToHandle<JSGPUBuffer>(s, args.get(0), &source, "source", false)
        || !ToHandle<JSGPUBuffer>(s, args.get(whole ? 1 : 2), &destination, "destination", false)) {
        return false;
    }

    if (!whole && (!ToInt(s, args.get(1), &sourceOffset, "sourceOffset", kEnforceRange)
                   || !ToInt(s, args.get(3), &destinationOffset, "destinationOffset", kEnforceRange))) {
        return false;
    }

    if (args.hasDefined(sizeAt)) {
        if (!ToInt(s, args[sizeAt], &size, "size", kEnforceRange)) {
            return false;
        }
    } else {
        /* What is left of the source */
        uint64_t whole = wgpuBufferGetSize(source);

        size = sourceOffset < whole ? whole - sourceOffset : 0;
    }

    wgpuCommandEncoderCopyBufferToBuffer(m_Handle, source, sourceOffset, destination, destinationOffset, size);

    return true;
}
// }}}

// {{{ Passes
/* setBindGroup(index, group, offsets) or setBindGroup(index, group, Uint32Array, start, length) */
template <typename H>
static bool SetBindGroup(JSContext *cx, JS::CallArgs &args, const char *where, H handle,
                         void (*set)(H, uint32_t, WGPUBindGroup, size_t, uint32_t const *))
{
    Scratch s(cx, where);
    uint32_t index;
    WGPUBindGroup group;

    if (!ToInt(s, args.get(0), &index, "index", kEnforceRange)
        || !ToHandle<JSGPUBindGroup>(s, args.get(1), &group, "bindGroup", true)) {
        return false;
    }

    if (!args.hasDefined(2)) {
        set(handle, index, group, 0, nullptr);
        return true;
    }

    if (args.length() < 4) {
        JS::RootedValueVector items(cx);

        if (!ToSequence(s, args[2], &items, "dynamicOffsets")) {
            return false;
        }

        uint32_t *offsets = s.alloc<uint32_t>(items.length());

        for (size_t i = 0; i < items.length(); i++) {
            if (!ToInt(s, items[i], &offsets[i], "dynamicOffsets", kEnforceRange)) {
                return false;
            }
        }

        set(handle, index, group, items.length(), offsets);

        return true;
    }

    uint64_t start;
    uint32_t length;

    if (!ToInt(s, args[3], &start, "dynamicOffsetsDataStart", kEnforceRange)
        || !ToInt(s, args.get(4), &length, "dynamicOffsetsDataLength", kEnforceRange)) {
        return false;
    }

    if (!args[2].isObject() || !JS_IsTypedArrayObject(&args[2].toObject())
        || JS_GetArrayBufferViewType(&args[2].toObject()) != JS::Scalar::Uint32) {
        return Throw(s, "dynamicOffsetsData is not a Uint32Array");
    }

    JSObject *array = &args[2].toObject();

    if (start > JS_GetTypedArrayLength(array) || length > JS_GetTypedArrayLength(array) - start) {
        return ThrowDOM(s, "OperationError", "dynamicOffsetsData doesn't have this range");
    }

    {
        JS::AutoCheckCannotGC nogc(cx);
        bool shared;
        uint32_t *data = static_cast<uint32_t *>(JS_GetArrayBufferViewData(array, &shared, nogc));

        /* Dawn copies them */
        set(handle, index, group, length, data + start);
    }

    return true;
}

/* setImmediates(rangeOffset, data, dataOffset, dataSize) */
template <typename H>
static bool SetImmediates(JSContext *cx, JS::CallArgs &args, const char *where, H handle,
                          void (*set)(H, uint32_t, void const *, size_t))
{
    Scratch s(cx, where);
    uint32_t offset;
    DataRange range;
    bool isData = false, ok;

    if (!ToInt(s, args.get(0), &offset, "rangeOffset", kEnforceRange)
        || !range.convert(s, args.get(2), args.get(3))) {
        return false;
    }

    {
        JS::AutoCheckCannotGC nogc(cx);
        uint8_t *data;
        size_t length;

        ok = range.resolve(args.get(1), &data, &length, &isData, nogc);

        if (ok) {
            set(handle, offset, data, length);
        }
    }

    if (!isData) {
        return Throw(s, "data is neither an ArrayBuffer nor a view");
    }

    return ok || ThrowDOM(s, "OperationError", "the data doesn't have this range");
}

bool JSGPUComputePassEncoder::JS_setBindGroup(JSContext *cx, JS::CallArgs &args)
{
    return SetBindGroup(cx, args, "GPUComputePassEncoder.setBindGroup", m_Handle,
                        wgpuComputePassEncoderSetBindGroup);
}

bool JSGPURenderPassEncoder::JS_setBindGroup(JSContext *cx, JS::CallArgs &args)
{
    return SetBindGroup(cx, args, "GPURenderPassEncoder.setBindGroup", m_Handle,
                        wgpuRenderPassEncoderSetBindGroup);
}

bool JSGPURenderBundleEncoder::JS_setBindGroup(JSContext *cx, JS::CallArgs &args)
{
    return SetBindGroup(cx, args, "GPURenderBundleEncoder.setBindGroup", m_Handle,
                        wgpuRenderBundleEncoderSetBindGroup);
}

bool JSGPUComputePassEncoder::JS_setImmediates(JSContext *cx, JS::CallArgs &args)
{
    return SetImmediates(cx, args, "GPUComputePassEncoder.setImmediates", m_Handle,
                         wgpuComputePassEncoderSetImmediates);
}

bool JSGPURenderPassEncoder::JS_setImmediates(JSContext *cx, JS::CallArgs &args)
{
    return SetImmediates(cx, args, "GPURenderPassEncoder.setImmediates", m_Handle,
                         wgpuRenderPassEncoderSetImmediates);
}

bool JSGPURenderBundleEncoder::JS_setImmediates(JSContext *cx, JS::CallArgs &args)
{
    return SetImmediates(cx, args, "GPURenderBundleEncoder.setImmediates", m_Handle,
                         wgpuRenderBundleEncoderSetImmediates);
}
// }}}

// {{{ GPUQueue
bool JSGPUQueue::JS_onSubmittedWorkDone(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedObject promise(cx, JS::NewPromiseObject(cx, nullptr));

    if (!promise) {
        return false;
    }

    WGPUQueueWorkDoneCallbackInfo info = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;

    info.callback = [](WGPUQueueWorkDoneStatus status, WGPUStringView message, void *userdata1,
                       void *userdata2) {
        std::unique_ptr<Request> request(static_cast<Request *>(userdata1));

        /* Also when the device was lost : the work will never be more done */
        if (status != WGPUQueueWorkDoneStatus_CallbackCancelled) {
            request->resolveUndefined();
        }
    };

    wgpuQueueOnSubmittedWorkDone(m_Handle, CallbackInfo(info, new Request(cx, promise)));

    args.rval().setObject(*promise);

    return true;
}

bool JSGPUQueue::JS_writeBuffer(JSContext *cx, JS::CallArgs &args)
{
    Scratch s(cx, "GPUQueue.writeBuffer");
    WGPUBuffer buffer;
    uint64_t offset;
    DataRange range;
    bool isData = false, ok;

    if (!ToHandle<JSGPUBuffer>(s, args.get(0), &buffer, "buffer", false)
        || !ToInt(s, args.get(1), &offset, "bufferOffset", kEnforceRange)
        || !range.convert(s, args.get(3), args.get(4))) {
        return false;
    }

    {
        JS::AutoCheckCannotGC nogc(cx);
        uint8_t *data;
        size_t length;

        ok = range.resolve(args.get(2), &data, &length, &isData, nogc);

        if (ok) {
            /* Copied before it returns */
            wgpuQueueWriteBuffer(m_Handle, buffer, offset, data, length);
        }
    }

    if (!isData) {
        return Throw(s, "data is neither an ArrayBuffer nor a view");
    }

    return ok || ThrowDOM(s, "OperationError", "the data doesn't have this range");
}

bool JSGPUQueue::JS_writeTexture(JSContext *cx, JS::CallArgs &args)
{
    Scratch s(cx, "GPUQueue.writeTexture");
    WGPUTexelCopyTextureInfo destination;
    WGPUTexelCopyBufferLayout layout;
    WGPUExtent3D size;
    bool isData;

    if (!From_GPUTexelCopyTextureInfo(s, args.get(0), &destination, "destination")
        || !From_GPUTexelCopyBufferLayout(s, args.get(2), &layout, "dataLayout")
        || !From_GPUExtent3D(s, args.get(3), &size, "size")) {
        return false;
    }

    {
        JS::AutoCheckCannotGC nogc(cx);
        uint8_t *data;
        size_t length, elementSize;

        isData = GetBytes(s, args.get(1), &data, &length, &elementSize, "data", nogc);

        if (isData) {
            /* The offset of the layout is in the data : Dawn checks that the rows are in it */
            wgpuQueueWriteTexture(m_Handle, &destination, data, length, &layout, &size);
        }
    }

    return isData || Throw(s, "data is neither an ArrayBuffer nor a view");
}

/*
    What copyExternalImageToTexture() takes as a picture : an Image or a
    Canvas of nidium (which is what the <img>, <canvas> and <video> of the DOM
    give), or pixels as an ImageData has them. Its pixels : RGBA, 8 bits, the
    top row first, with the alpha the picture has.
*/
struct ExternalImage {
    std::vector<uint8_t> pixels;
    uint32_t width = 0, height = 0;
    bool premultiplied = false;
};

/* The part of an image of Skia that starts at x, y : out->width and out->height say how much */
static bool ReadImage(Scratch &s, SkImage *image, uint32_t x, uint32_t y, ExternalImage *out)
{
    out->premultiplied = image->alphaType() != kUnpremul_SkAlphaType;
    out->pixels.resize(static_cast<size_t>(out->width) * out->height * 4);

    if (out->pixels.empty()) {
        /* Nothing is asked : Skia has no picture without pixels */
        return true;
    }

    SkImageInfo info = SkImageInfo::Make(out->width, out->height, kRGBA_8888_SkColorType,
                                         out->premultiplied ? kPremul_SkAlphaType : kUnpremul_SkAlphaType);

    if (!image->readPixels(Graphics::SkiaContext::GetGrContext(), info, out->pixels.data(),
                           static_cast<size_t>(out->width) * 4, x, y)) {
        return ThrowDOM(s, "OperationError", "the pixels of the source can't be read");
    }

    return true;
}

/* |width| x |height| pixels of |source| from x, y. They have to be in it */
static bool ReadExternalImage(Scratch &s, JS::HandleValue source, uint32_t x, uint32_t y, uint32_t width,
                              uint32_t height, ExternalImage *out)
{
    JSContext *cx = s.cx;
    const char *what = "GPUCopyExternalImageSourceInfo.source";

    if (!source.isObject()) {
        return Throw(s, "%s is not an image, a canvas nor an ImageData", what);
    }

    JS::RootedObject obj(cx, &source.toObject());
    auto inside = [&](uint32_t sourceWidth, uint32_t sourceHeight) {
        if (static_cast<uint64_t>(x) + width > sourceWidth || static_cast<uint64_t>(y) + height > sourceHeight) {
            return ThrowDOM(s, "OperationError", "the copy (%ux%u at %u,%u) is out of the source (%ux%u)",
                            width, height, x, y, sourceWidth, sourceHeight);
        }

        return true;
    };

    out->width  = width;
    out->height = height;

    if (JSImage::InstanceOf(obj)) {
        Graphics::Image *image = JSImage::JSObjectToImage(obj);

        if (!image || !image->m_Image) {
            return ThrowDOM(s, "InvalidStateError", "%s: the image isn't loaded", what);
        }

        return inside(image->m_Image->width(), image->m_Image->height())
               && ReadImage(s, image->m_Image.get(), x, y, out);
    }

    if (JSCanvas::InstanceOf(obj)) {
        Graphics::CanvasHandler *handler = JSCanvas::GetInstance(obj)->getHandler();
        Graphics::CanvasContext *context = handler ? handler->getContext() : nullptr;
        sk_sp<SkImage> image;

        if (!context) {
            return ThrowDOM(s, "InvalidStateError", "%s: the canvas has no context", what);
        }

        switch (context->getContextType()) {
            case Graphics::CanvasContext::CONTEXT_2D: {
                sk_sp<SkSurface> surface
                    = static_cast<Canvas2DContext *>(context)->getSkiaContext()->getSurface();

                image = surface ? surface->makeImageSnapshot() : nullptr;
                break;
            }
            case Graphics::CanvasContext::CONTEXT_WEBGL: {
                /* The pixels of its framebuffer, the bottom row first */
                int w = 0, h = 0;
                uint8_t *pixels = context->getPixels();

                context->getSize(&w, &h);

                if (!pixels) {
                    return ThrowDOM(s, "OperationError", "the pixels of the canvas can't be read");
                }

                if (!inside(w, h)) {
                    return false;
                }

                /* Unless its context was asked not to ({ premultipliedAlpha: false }) */
                out->premultiplied =
                    static_cast<Graphics::Canvas3DContext *>(context)->getAttributes().premultipliedAlpha;
                out->pixels.resize(static_cast<size_t>(width) * height * 4);

                for (uint32_t row = 0; row < height; row++) {
                    memcpy(&out->pixels[static_cast<size_t>(row) * width * 4],
                           pixels + (static_cast<size_t>(h - 1 - (y + row)) * w + x) * 4,
                           static_cast<size_t>(width) * 4);
                }

                return true;
            }
            default:
                /* Its texture belongs to its device, which may be another one */
                return NotSupported(s, "a canvas with a webgpu context as source");
        }

        if (!image) {
            return ThrowDOM(s, "OperationError", "the pixels of the canvas can't be read");
        }

        return inside(image->width(), image->height()) && ReadImage(s, image.get(), x, y, out);
    }

    /* An ImageData : { data, width, height }, not premultiplied */
    JS::RootedValue data(cx), v(cx);
    uint32_t sourceWidth = 0, sourceHeight = 0;

    if (!JS_GetProperty(cx, obj, "data", &data)) {
        return false;
    }

    if (!data.isObject()
        || !(JS_IsTypedArrayObject(&data.toObject()) || JS::IsArrayBufferObject(&data.toObject()))) {
        return Throw(s, "%s is not an image, a canvas nor an ImageData", what);
    }

    if (!JS_GetProperty(cx, obj, "width", &v) || !ToInt(s, v, &sourceWidth, "the width of the source", kEnforceRange)
        || !JS_GetProperty(cx, obj, "height", &v)
        || !ToInt(s, v, &sourceHeight, "the height of the source", kEnforceRange) || !inside(sourceWidth, sourceHeight)) {
        return false;
    }

    out->premultiplied = false;
    out->pixels.resize(static_cast<size_t>(width) * height * 4);

    bool enough = false;

    {
        /* Nothing is thrown while the data is used */
        JS::AutoCheckCannotGC nogc(cx);
        uint8_t *bytes;
        size_t length, elementSize;

        enough = GetBytes(s, data, &bytes, &length, &elementSize, "data", nogc)
                 && length >= static_cast<size_t>(sourceWidth) * sourceHeight * 4;

        for (uint32_t row = 0; enough && row < height; row++) {
            memcpy(&out->pixels[static_cast<size_t>(row) * width * 4],
                   bytes + (static_cast<size_t>(y + row) * sourceWidth + x) * 4, static_cast<size_t>(width) * 4);
        }
    }

    return enough || ThrowDOM(s, "OperationError", "the data of the source is smaller than its size");
}

bool JSGPUQueue::JS_copyExternalImageToTexture(JSContext *cx, JS::CallArgs &args)
{
    Scratch s(cx, "GPUQueue.copyExternalImageToTexture");
    JS::RootedObject source(cx), destination(cx);
    JS::RootedValue picture(cx), v(cx);
    WGPUTexelCopyTextureInfo target;
    WGPUExtent3D size;
    uint32_t x = 0, y = 0, colorSpace = 0;
    bool flipY = false, premultiplied = false;

    static const EnumName colorSpaces[] = { { "display-p3", 1 }, { "srgb", 0 } };

    if (!ToDictionary(s, args.get(0), &source, "source")) {
        return false;
    }

    if (!source) {
        return Required(s, "source");
    }

    if (!GetMember(s, source, "source", &picture)) {
        return false;
    }

    if (picture.isUndefined()) {
        return Required(s, "GPUCopyExternalImageSourceInfo.source");
    }

    /* GPUOrigin2D : a list or a dictionary */
    if (!GetMember(s, source, "origin", &v)) {
        return false;
    }

    if (!v.isUndefined()) {
        JS::RootedValueVector items(cx);
        bool iterable = false;

        if (!ToOptionalSequence(s, v, &items, &iterable, "GPUCopyExternalImageSourceInfo.origin")) {
            return false;
        }

        if (iterable) {
            if (items.length() > 2) {
                return BadLength(s, "GPUCopyExternalImageSourceInfo.origin", items.length());
            }

            if ((items.length() > 0 && !ToInt(s, items[0], &x, "GPUOrigin2D.x", kEnforceRange))
                || (items.length() > 1 && !ToInt(s, items[1], &y, "GPUOrigin2D.y", kEnforceRange))) {
                return false;
            }
        } else {
            JS::RootedObject origin(cx);
            JS::RootedValue member(cx);

            if (!ToDictionary(s, v, &origin, "GPUCopyExternalImageSourceInfo.origin")
                || !GetMember(s, origin, "x", &member)
                || (!member.isUndefined() && !ToInt(s, member, &x, "GPUOrigin2DDict.x", kEnforceRange))
                || !GetMember(s, origin, "y", &member)
                || (!member.isUndefined() && !ToInt(s, member, &y, "GPUOrigin2DDict.y", kEnforceRange))) {
                return false;
            }
        }
    }

    if (!GetMember(s, source, "flipY", &v)) {
        return false;
    }

    flipY = JS::ToBoolean(v);

    /* GPUCopyExternalImageDestInfo : a GPUTexelCopyTextureInfo with two more members */
    if (!From_GPUTexelCopyTextureInfo(s, args.get(1), &target, "destination")
        || !ToDictionary(s, args.get(1), &destination, "destination")
        || !GetMember(s, destination, "colorSpace", &v)
        || (!v.isUndefined()
            && !FindEnum(s, v, colorSpaces, 2, &colorSpace, "GPUCopyExternalImageDestInfo.colorSpace",
                         "PredefinedColorSpace"))
        || !GetMember(s, destination, "premultipliedAlpha", &v)) {
        return false;
    }

    premultiplied = JS::ToBoolean(v);

    if (!From_GPUExtent3D(s, args.get(2), &size, "copySize")) {
        return false;
    }

    if (size.depthOrArrayLayers > 1) {
        return ThrowDOM(s, "OperationError", "copySize: a picture has one layer, not %u", size.depthOrArrayLayers);
    }

    ExternalImage image;

    /* Also for nothing : what the source is, and where the copy starts, are checked */
    if (!ReadExternalImage(s, picture, x, y, size.width, size.height, &image)) {
        return false;
    }

    if (size.width == 0 || size.height == 0 || size.depthOrArrayLayers == 0) {
        return true;
    }

    /*
        The pixels in a texture, that Dawn copies as a browser has to : to the
        format of the destination, flipped, with the alpha that is asked for.
    */
    WGPUTextureDescriptor descriptor = WGPU_TEXTURE_DESCRIPTOR_INIT;

    descriptor.usage  = WGPUTextureUsage_CopyDst | WGPUTextureUsage_CopySrc | WGPUTextureUsage_TextureBinding;
    descriptor.size   = { size.width, size.height, 1 };
    descriptor.format = WGPUTextureFormat_RGBA8Unorm;

    WGPUTexture pixels = wgpuDeviceCreateTexture(m_Device, &descriptor);

    if (!pixels) {
        return ThrowDOM(s, "OperationError", "no texture for the pixels of the source");
    }

    WGPUTexelCopyTextureInfo from   = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
    WGPUExtent3D extent              = { size.width, size.height, 1 };

    from.texture        = pixels;
    layout.bytesPerRow  = size.width * 4;
    layout.rowsPerImage = size.height;

    wgpuQueueWriteTexture(m_Handle, &from, image.pixels.data(), image.pixels.size(), &layout, &extent);

    WGPUCopyTextureForBrowserOptions options = WGPU_COPY_TEXTURE_FOR_BROWSER_OPTIONS_INIT;

    options.flipY        = flipY;
    options.srcAlphaMode = image.premultiplied ? WGPUAlphaMode_Premultiplied : WGPUAlphaMode_Unpremultiplied;
    options.dstAlphaMode = premultiplied ? WGPUAlphaMode_Premultiplied : WGPUAlphaMode_Unpremultiplied;

    wgpuQueueCopyTextureForBrowser(m_Handle, &from, &target, &extent, &options);

    /* Freed once the copy is done */
    wgpuTextureDestroy(pixels);
    wgpuTextureRelease(pixels);

    return true;
}
// }}}

} // namespace WebGPU

// {{{ Registration
bool JSWebGPU::RegisterObject(JSContext *cx)
{
    using namespace WebGPU;

    JS::RootedObject global(cx, JS::CurrentGlobalOrNull(cx));

    if (!RegisterGenerated(cx)) {
        return false;
    }

    JSGPUCanvasContext::RegisterObject(cx);

    /* The classes that are JS, and what calls them */
    JS::CompileOptions options(cx);
    options.setFileAndLine("nidium:webgpu", 1);

    JS::RootedFunction factory(cx,
                               JSUtils::CompileFunction(cx, options, g_WebGPUScript, strlen(g_WebGPUScript)));
    JS::RootedValue hooks(cx);

    if (!factory || !JSUtils::CallFunction(cx, global, factory, JS::HandleValueArray::empty(), &hooks)
        || !hooks.isObject()) {
        return false;
    }

    /* The instance of Dawn is only made when something asks for an adapter */
    JSGPU *native = new JSGPU(nullptr);
    JS::RootedObject gpu(cx, ClassMapper<JSGPU>::CreateObject(cx, native));

    if (!gpu) {
        delete native;
        return false;
    }

    native->m_Hooks = &hooks.toObject();
    native->root();

    g_GPU    = native;
    g_Thread = pthread_self();

    /* Once : a context that is made again (an application that is reloaded) has the same loop */
    if (!g_Net) {
        g_Net = NidiumJS::GetNet();
        APE_loop_add_wakeup_callback(g_Net, Events_Wakeup, nullptr);
    }

    /* Where navigator.gpu comes from */
    JS::RootedValue nidium(cx);

    if (!JS_GetProperty(cx, global, "__nidium__", &nidium) || !nidium.isObject()) {
        return false;
    }

    JS::RootedObject nidiumObj(cx, &nidium.toObject());

    return JS_DefineProperty(cx, nidiumObj, "gpu", gpu, JSPROP_ENUMERATE | JSPROP_READONLY | JSPROP_PERMANENT);
}
// }}}

} // namespace Binding
} // namespace Nidium
