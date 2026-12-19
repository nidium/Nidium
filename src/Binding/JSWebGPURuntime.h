/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jswebgpuruntime_h__
#define binding_jswebgpuruntime_h__

/*
    What the generated WebGPU bindings are made of (JSWebGPUGenerated.cpp,
    written by tools/webgpu/generate.py) : the conversions of the values of
    JS, the base of the classes, and the members some of them have.
    Implemented in JSWebGPU.cpp, which is also what uses the generated code.
*/

#include <stdlib.h>

#include <atomic>
#include <cmath>
#include <functional>
#include <limits>
#include <string>
#include <vector>

#include <dawn/webgpu.h>

#include "Binding/ClassMapper.h"
#include "Binding/ClassMapperWithEvents.h"
#include "Binding/JSUtils.h"

namespace Nidium {
namespace Binding {
namespace WebGPU {

// {{{ Scratch
/*
    What a call needs until it returns : the memory of the structures given to
    Dawn (arrays, strings), and the JS objects whose handles are in them.
    The first variable of a native : it's a root, destroyed after the others.
*/
class Scratch
{
public:
    Scratch(v8::Isolate *cx, const char *where) : cx(cx), where(where)
    {
    }

    ~Scratch()
    {
        for (auto &release : m_Later) {
            release();
        }

        for (void *block : m_Blocks) {
            free(block);
        }
    }

    Scratch(const Scratch &) = delete;
    Scratch &operator=(const Scratch &) = delete;

    /* Zeroed. Never null : an empty array has an address too */
    template <typename T>
    T *alloc(size_t count = 1)
    {
        void *block = calloc(count ? count : 1, sizeof(T));

        if (!block) {
            abort();
        }

        m_Blocks.push_back(block);

        return static_cast<T *>(block);
    }

    /*
        The object a handle was taken from stays alive until the call ends :
        a getter can give an object nothing else refers to.
    */
    bool keep(v8::Local<v8::Object> obj)
    {
        m_Kept.emplace_back(cx, obj);

        return true;
    }

    /* Called when the call ends */
    void later(std::function<void()> release)
    {
        m_Later.push_back(std::move(release));
    }

    v8::Isolate *cx;
    /* "GPUDevice.createBuffer" : what the messages of the errors start with */
    const char *where;

private:
    /* Roots : a handle can be the one of a scope that ends before the call does */
    std::vector<v8::Global<v8::Object>> m_Kept;
    std::vector<void *> m_Blocks;
    std::vector<std::function<void()>> m_Later;
};
// }}}

// {{{ Errors
/* All throw and return false */
bool Throw(Scratch &s, const char *format, ...) __attribute__((format(printf, 2, 3)));
bool Required(Scratch &s, const char *what);
bool NotSupported(Scratch &s, const char *what);
bool BadLength(Scratch &s, const char *what, size_t length);
// }}}

// {{{ Values
/* What Web IDL does with a number that isn't an integer of the type */
enum IntMode {
    kWrap,
    kEnforceRange,
    kClamp
};

bool ToIntegerNumber(Scratch &s, v8::Local<v8::Value> v, double *out, const char *what, IntMode mode, double min,
                     double max);

template <typename T>
bool ToInt(Scratch &s, v8::Local<v8::Value> v, T *out, const char *what, IntMode mode)
{
    if (v->IsInt32() && v.As<v8::Int32>()->Value() >= 0
        && static_cast<uint64_t>(v.As<v8::Int32>()->Value()) <= static_cast<uint64_t>(std::numeric_limits<T>::max())) {
        *out = static_cast<T>(v.As<v8::Int32>()->Value());
        return true;
    }

    if (mode == kWrap) {
        uint64_t number;

        if (!JSUtils::ToUint64(s.cx, v, &number)) {
            return false;
        }

        *out = static_cast<T>(number);

        return true;
    }

    /* Integers of 64 bits are the ones a number of JS has exactly */
    const double safe = 9007199254740991.0;
    double min = std::numeric_limits<T>::is_signed
                     ? (sizeof(T) == 8 ? -safe : static_cast<double>(std::numeric_limits<T>::lowest()))
                     : 0;
    double max = sizeof(T) == 8 ? safe : static_cast<double>(std::numeric_limits<T>::max());
    double number;

    if (!ToIntegerNumber(s, v, &number, what, mode, min, max)) {
        return false;
    }

    *out = static_cast<T>(number);

    return true;
}

/* restricted : not NaN nor infinite */
bool ToFloat(Scratch &s, v8::Local<v8::Value> v, float *out, const char *what, bool restricted);
bool ToFloat(Scratch &s, v8::Local<v8::Value> v, double *out, const char *what, bool restricted);

/* UTF-8, in the memory of the call */
bool ToStringView(Scratch &s, v8::Local<v8::Value> v, WGPUStringView *out);

struct EnumName {
    const char *name;
    uint32_t value;
};

/* names : sorted, as strcmp() does. type : the name of the enum, for the error */
bool FindEnum(Scratch &s, v8::Local<v8::Value> v, const EnumName *names, size_t count, uint32_t *out,
              const char *what, const char *type);

/* The handle of an object of Dawn, from the JS object of its class */
template <typename T>
bool ToHandle(Scratch &s, v8::Local<v8::Value> v, typename T::Handle *out, const char *what, bool nullable)
{
    if (nullable && v->IsNullOrUndefined()) {
        *out = nullptr;
        return true;
    }

    T *native = v->IsObject() ? T::GetInstance(v.As<v8::Object>()) : nullptr;

    if (!native) {
        return Throw(s, "%s is not a %s", what, T::Name());
    }

    if (!s.keep(v.As<v8::Object>())) {
        return false;
    }

    *out = native->handle();

    return true;
}

/* A dictionary : null when it isn't given, which is an empty one */
bool ToDictionary(Scratch &s, v8::Local<v8::Value> v, v8::Local<v8::Object> *obj, const char *what);
/* undefined for a dictionary that wasn't given */
bool GetMember(Scratch &s, v8::Local<v8::Object> obj, const char *name, v8::Local<v8::Value> *out);
/* The values of an iterable (an array, a typed array...) */
bool ToSequence(Scratch &s, v8::Local<v8::Value> v, std::vector<v8::Local<v8::Value>> *items, const char *what);
/* The same, for what can also be something else : iterable is then false */
bool ToOptionalSequence(Scratch &s, v8::Local<v8::Value> v, std::vector<v8::Local<v8::Value>> *items, bool *iterable,
                        const char *what);

/* A texture stands for a view of all of it, released when the call ends */
bool ToTextureView(Scratch &s, v8::Local<v8::Value> v, WGPUTextureView *out, const char *what);
/* "auto" is no layout */
bool ToPipelineLayout(Scratch &s, v8::Local<v8::Value> v, WGPUPipelineLayout *out, const char *what);

/* The bytes of an ArrayBuffer or of a view, and the size of an element of it (1 unless it's a typed array) */
bool GetBytes(Scratch &s, v8::Local<v8::Value> v, uint8_t **data, size_t *length, size_t *elementSize,
              const char *what);

bool ReturnEnum(v8::Isolate *cx, JSRval vp, const char *name);

struct NamedNumber {
    const char *name;
    double value;
};

/* An object of the global one with these numbers : GPUBufferUsage... */
bool DefineConstants(v8::Isolate *cx, const char *name, const NamedNumber *constants, size_t count);
// }}}

// {{{ GPUObject
/*
    The JS class of an object of Dawn. The JS object owns one reference of
    the handle. Dawn keeps what an object needs alive by itself : the classes
    don't refer to each other.

    T : the class (generated), which has Name(), AddRef(), Release() and SetLabel()
*/
template <typename T, typename H, template <typename> class Base = ClassMapper>
class GPUObject : public Base<T>
{
public:
    typedef H Handle;

    explicit GPUObject(H handle) : m_Handle(handle)
    {
    }

    virtual ~GPUObject()
    {
        if (m_Handle) {
            T::Release(m_Handle);
        }
    }

    H handle() const
    {
        return m_Handle;
    }

    /* The JS object of a handle : takes its reference. Null with an exception pending */
    static v8::Local<v8::Object> New(v8::Isolate *cx, H handle, const WGPUStringView *label = nullptr)
    {
        if (!handle) {
            JSUtils::ReportError(cx, "WebGPU: the object could not be created");
            return {};
        }

        T *native = new T(handle);

        if (label && label->data) {
            native->m_Label.assign(label->data, label->length);
        }

        v8::Local<v8::Object> obj = ClassMapper<T>::CreateObject(cx, native);

        if (obj.IsEmpty()) {
            delete native;
        }

        return obj;
    }

    bool getLabel(v8::Isolate *cx, JSRval vp)
    {
        v8::Local<v8::String> str = JSUtils::NewString(cx, m_Label.c_str(), m_Label.size());

        if (str.IsEmpty()) {
            return false;
        }

        vp.setString(str);

        return true;
    }

    bool setLabel(v8::Isolate *cx, v8::Local<v8::Value> vp)
    {
        Scratch s(cx, "label");
        WGPUStringView label = WGPU_STRING_VIEW_INIT;

        if (!ToStringView(s, vp, &label)) {
            return false;
        }

        m_Label.assign(label.data, label.length);
        T::SetLabel(m_Handle, label);

        return true;
    }

protected:
    H m_Handle;
    std::string m_Label;
};

template <typename T>
bool ReturnObject(v8::Isolate *cx, JSCallArgs &args, typename T::Handle handle,
                  const WGPUStringView *label = nullptr)
{
    v8::Local<v8::Object> obj = T::New(cx, handle, label);

    if (obj.IsEmpty()) {
        return false;
    }

    args.rval().setObject(obj);

    return true;
}
// }}}

// {{{ Members of the classes
inline void TraceObject(JSTracer *trc, JSHeap<v8::Object> &obj, const char *name)
{
    if (obj) {
        obj.trace(trc);
    }
}

/* GPU : the instance, made when it's first needed */
class InstanceState
{
public:
    ~InstanceState();

    void traceState(JSTracer *trc)
    {
        TraceObject(trc, m_WGSLFeatures, "GPU.wgslLanguageFeatures");
        TraceObject(trc, m_Hooks, "GPU hooks");
    }

    JSHeap<v8::Object> m_WGSLFeatures;
    /* The functions of JSWebGPUScript.h */
    JSHeap<v8::Object> m_Hooks;
};

/* GPUAdapter : the objects it always gives */
class AdapterState
{
public:
    void traceState(JSTracer *trc)
    {
        TraceObject(trc, m_Features, "GPUAdapter.features");
        TraceObject(trc, m_Limits, "GPUAdapter.limits");
        TraceObject(trc, m_Info, "GPUAdapter.info");
    }

    JSHeap<v8::Object> m_Features;
    JSHeap<v8::Object> m_Limits;
    JSHeap<v8::Object> m_Info;
    /* A device was made : an adapter gives one */
    bool m_Consumed = false;
};

class JSGPUDevice;

/*
    What the callbacks Dawn has for a device are given : Dawn can call them
    after the JS object is gone (the device lives as long as what it made).
    Deleted once the device is lost, which Dawn always tells, and its JS
    object gone.
*/
struct DeviceLink {
    JSGPUDevice *device = nullptr;
    std::atomic<int> refs{0};

    void release()
    {
        if (--refs == 0) {
            delete this;
        }
    }
};

/* GPUDevice */
class DeviceState
{
public:
    ~DeviceState()
    {
        if (m_Link) {
            m_Link->device = nullptr;
            m_Link->release();
        }
    }

    void traceState(JSTracer *trc)
    {
        TraceObject(trc, m_Features, "GPUDevice.features");
        TraceObject(trc, m_Limits, "GPUDevice.limits");
        TraceObject(trc, m_AdapterInfo, "GPUDevice.adapterInfo");
        TraceObject(trc, m_Queue, "GPUDevice.queue");
        TraceObject(trc, m_Lost, "GPUDevice.lost");
    }

    JSHeap<v8::Object> m_Features;
    JSHeap<v8::Object> m_Limits;
    JSHeap<v8::Object> m_AdapterInfo;
    JSHeap<v8::Object> m_Queue;
    /* The promise */
    JSHeap<v8::Object> m_Lost;
    DeviceLink *m_Link = nullptr;
};

/* GPUBuffer : the ArrayBuffers of its mapped memory, which end with the mapping */
class BufferState
{
public:
    void traceState(JSTracer *trc)
    {
        for (auto &range : m_Ranges) {
            TraceObject(trc, range, "GPUBuffer range");
        }
    }

    std::vector<JSHeap<v8::Object>> m_Ranges;
};

/* GPUQueue : its device, which Dawn doesn't tell */
class QueueState
{
public:
    ~QueueState()
    {
        if (m_Device) {
            wgpuDeviceRelease(m_Device);
        }
    }

    void traceState(JSTracer *trc)
    {
    }

    WGPUDevice m_Device = nullptr;
};
// }}}

// {{{ Events
/*
    Dawn completes what was asked (a buffer to map, a pipeline to compile...)
    when it's told to look : wgpuInstanceProcessEvents(), which calls the
    callbacks. A timer does it while something is awaited, and never
    otherwise.
*/
class Events
{
public:
    /* The instance of Dawn of the process, created the first time */
    static WGPUInstance Instance();
    /* Null as long as nothing asked for it */
    static WGPUInstance InstanceIfAny();

    /* Something is awaited, until Done() */
    static void Wait();
    static void Done();

    /* Something has to be told to JS soon (an error nobody caught) */
    static void Kick();

    /* The callbacks that are due, now. Also called by what presents a canvas */
    static void Process();
};
// }}}

} // namespace WebGPU
} // namespace Binding
} // namespace Nidium

#endif
