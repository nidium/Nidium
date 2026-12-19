/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What the binding of nidium on V8 relies on, checked alone against the library :

    A native object is plain C++ (new and delete), as it is with SpiderMonkey. A small
    object of the C++ heap of V8, the cell, is what its JS object wraps : the collector
    traces the cell, which lets the native object show its references (jsTrace()), and
    deletes the native object when it sweeps the cell.

    - a v8::TracedReference that is a member of the native object (so out of the C++
      heap) keeps what it refers to as long as the cell is traced, and no longer : a
      native object that refers to its own JS object is collected ;
    - the JS object of a native one is known by a weak v8::Global, empty from the time
      the object is found dead, so before the native object is deleted ;
    - root() makes this global strong.

    usage: lifetime [flags of V8]      (--stress-incremental-marking, --gc-interval=N...)
*/

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#include <cppgc/allocation.h>
#include <cppgc/garbage-collected.h>
#include <cppgc/heap.h>
#include <cppgc/visitor.h>
#include <libplatform/libplatform.h>
#include <v8-cppgc.h>
#include <v8.h>

static int g_Alive       = 0;
static int g_Deleted     = 0;
static int g_DeletedLive = 0; // deleted while their JS object was still known

class Native;

class Cell final : public v8::Object::Wrappable
{
public:
    explicit Cell(Native *native) : m_Native(native) {}
    ~Cell() override;

    void Trace(cppgc::Visitor *visitor) const override;

    Native *m_Native;
};

class Native
{
public:
    Native(v8::Isolate *isolate, v8::Local<v8::Object> obj)
        : m_Instance(isolate, obj)
    {
        m_Instance.SetWeak();
        g_Alive++;
    }

    ~Native()
    {
        g_Alive--;
        g_Deleted++;
        if (!m_Instance.IsEmpty()) {
            g_DeletedLive++;
        }
    }

    void jsTrace(cppgc::Visitor *visitor) const
    {
        visitor->Trace(m_Held);
    }

    v8::Global<v8::Object> m_Instance;
    v8::TracedReference<v8::Value> m_Held;
    int m_Number = 0;
};

Cell::~Cell()
{
    delete m_Native;
}

void Cell::Trace(cppgc::Visitor *visitor) const
{
    m_Native->jsTrace(visitor);
}

static Native *Unwrap(const v8::FunctionCallbackInfo<v8::Value> &args)
{
    Cell *cell = v8::Object::Unwrap<v8::CppHeapPointerTag::kDefaultTag, Cell>(
        args.GetIsolate(), args.This());

    return cell ? cell->m_Native : nullptr;
}

static void Thing_constructor(const v8::FunctionCallbackInfo<v8::Value> &args)
{
    v8::Isolate *isolate = args.GetIsolate();
    Native *native       = new Native(isolate, args.This());

    native->m_Number
        = args[0]->Int32Value(isolate->GetCurrentContext()).FromMaybe(0);

    Cell *cell = cppgc::MakeGarbageCollected<Cell>(
        isolate->GetCppHeap()->GetAllocationHandle(), native);

    v8::Object::Wrap<v8::CppHeapPointerTag::kDefaultTag>(isolate, args.This(),
                                                         cell);
}

static void Thing_hold(const v8::FunctionCallbackInfo<v8::Value> &args)
{
    Native *native = Unwrap(args);
    if (!native) return;

    native->m_Held.Reset(args.GetIsolate(), args[0]);
}

static void Thing_held(const v8::FunctionCallbackInfo<v8::Value> &args)
{
    Native *native = Unwrap(args);
    if (!native || native->m_Held.IsEmpty()) return;

    args.GetReturnValue().Set(native->m_Held.Get(args.GetIsolate()));
}

static void Thing_number(const v8::FunctionCallbackInfo<v8::Value> &args)
{
    Native *native = Unwrap(args);
    if (!native) return;

    args.GetReturnValue().Set(native->m_Number);
}

static void Thing_root(const v8::FunctionCallbackInfo<v8::Value> &args)
{
    Native *native = Unwrap(args);
    if (native) native->m_Instance.ClearWeak<void>();
}

static void Thing_unroot(const v8::FunctionCallbackInfo<v8::Value> &args)
{
    Native *native = Unwrap(args);
    if (native) native->m_Instance.SetWeak();
}

static void Alive(const v8::FunctionCallbackInfo<v8::Value> &args)
{
    args.GetReturnValue().Set(g_Alive);
}

// A full collection, with the sweeping of the C++ heap done when it returns
static void Collect(const v8::FunctionCallbackInfo<v8::Value> &args)
{
    v8::Isolate *isolate = args.GetIsolate();

    /*
        Without looking for pointers to cells in the native stack : nothing here
        has one, and a value that looks like one (once in sixty runs) kept a
        whole cycle alive
    */
    for (int i = 0; i < 2; i++) {
        isolate->RequestGarbageCollectionForTesting(
            v8::Isolate::kFullGarbageCollection,
            cppgc::EmbedderStackState::kNoHeapPointers);
    }
}

static void Print(const v8::FunctionCallbackInfo<v8::Value> &args)
{
    v8::String::Utf8Value str(args.GetIsolate(), args[0]);
    printf("%s\n", *str);
}

// Each part runs in a function of its own : the frame of the script would otherwise
// still have, when collect() runs, the last values of the variables of its loops.
static const char *kScript = R"JS(
    let failures = 0;
    function check(what, cond) {
        if (!cond) { failures++; print("FAIL " + what + " (" + (alive() - base) + " alive)"); }
        else print("ok   " + what);
    }
    function intact(round) {
        for (const t of kept) {
            const h = t.held();
            if (!h || h.marker !== t.number() || h.pad[7] !== t.number()) return false;
            if (round !== undefined && h.round !== round) return false;
        }
        return true;
    }

    collect();
    const base = alive();
    var kept = [];

    // 1. What a native object holds lives as long as its JS object
    (function() {
        for (let i = 0; i < 20000; i++) {
            const t = new Thing(i);
            t.hold({ marker: i, pad: new Array(8).fill(i) });
            if (i % 10 == 0) kept.push(t);
        }
    })();
    collect();
    check("the things nobody refers to are deleted", alive() == base + 2000);
    check("the things that are kept hold what they were given", intact());

    // 2. A change of what is held, with garbage made in between
    (function() {
        for (let round = 0; round < 20; round++) {
            for (const t of kept) {
                t.hold({ marker: t.number(), round, pad: new Array(8).fill(t.number()) });
            }
            for (let i = 0; i < 2000; i++) new Thing(i).hold(new Thing(i));
        }
    })();
    collect();
    check("after 20 rounds of new values", intact(19));
    check("and nothing else is left", alive() == base + 2000);

    // 3. Cycles through the native side are collected
    kept = [];
    (function() {
        for (let i = 0; i < 1000; i++) {
            const a = new Thing(i), b = new Thing(i);
            a.hold(b); b.hold(a);
            const c = new Thing(i);
            c.hold(c);
            const d = new Thing(i);
            d.hold({ back: d });
        }
    })();
    collect();
    check("cycles are collected", alive() == base);

    // 4. A rooted thing stays with what it holds, and goes once it isn't rooted
    (function() {
        for (let i = 0; i < 100; i++) {
            const t = new Thing(i);
            t.hold({ self: t, marker: i, pad: new Array(8).fill(i) });
            t.root();
            if (i == 0) globalThis.first = t;
        }
    })();
    collect();
    check("rooted things stay", alive() == base + 100);

    (function() {
        // Each one holds an object that has it : found again from there
        const h = first.held();
        check("with what they hold", h.self === first && h.pad[7] === 0);
        first.unroot();
        delete globalThis.first;
    })();
    collect();
    check("an unrooted one is deleted", alive() == base + 99);

    (function() {
        const t = new Thing(7);
        t.hold({ marker: 7 });
        globalThis.last = t;
    })();
    collect();
    check("a thing of the global object stays", alive() == base + 100 && last.held().marker === 7);

    failures;
)JS";

int main(int argc, char **argv)
{
    v8::V8::SetFlagsFromString("--expose-gc");
    v8::V8::SetFlagsFromCommandLine(&argc, argv, true);

    std::unique_ptr<v8::Platform> platform = v8::platform::NewDefaultPlatform();
    v8::V8::InitializePlatform(platform.get());
    v8::V8::Initialize();

    v8::Isolate::CreateParams params;
    params.array_buffer_allocator
        = v8::ArrayBuffer::Allocator::NewDefaultAllocator();

    /*
        As nidium makes it : the natives are only traced by the thread of the
        isolate (with the default they are traced by the marker threads too)
    */
    v8::CppHeapCreateParams heapParams({});
    heapParams.marking_support = cppgc::Heap::MarkingType::kIncremental;
    params.cpp_heap = v8::CppHeap::Create(platform.get(), heapParams).release();

    v8::Isolate *isolate = v8::Isolate::New(params);
    int failures         = 1;

    {
        v8::Isolate::Scope isolateScope(isolate);
        v8::HandleScope scope(isolate);

        v8::Local<v8::ObjectTemplate> global = v8::ObjectTemplate::New(isolate);

        v8::Local<v8::FunctionTemplate> thing
            = v8::FunctionTemplate::New(isolate, Thing_constructor);
        v8::Local<v8::Signature> sig = v8::Signature::New(isolate, thing);
        v8::Local<v8::ObjectTemplate> proto = thing->PrototypeTemplate();

#define METHOD(name)                                                           \
    proto->Set(isolate, #name,                                                 \
               v8::FunctionTemplate::New(isolate, Thing_##name,                \
                                         v8::Local<v8::Value>(), sig))
        METHOD(hold);
        METHOD(held);
        METHOD(number);
        METHOD(root);
        METHOD(unroot);
#undef METHOD

        global->Set(isolate, "Thing", thing);
        global->Set(isolate, "alive", v8::FunctionTemplate::New(isolate, Alive));
        global->Set(isolate, "collect",
                    v8::FunctionTemplate::New(isolate, Collect));
        global->Set(isolate, "print", v8::FunctionTemplate::New(isolate, Print));

        v8::Local<v8::Context> context
            = v8::Context::New(isolate, nullptr, global);
        v8::Context::Scope contextScope(context);
        v8::TryCatch tryCatch(isolate);

        v8::Local<v8::String> source
            = v8::String::NewFromUtf8(isolate, kScript).ToLocalChecked();
        v8::Local<v8::Script> script;
        v8::Local<v8::Value> result;

        if (v8::Script::Compile(context, source).ToLocal(&script)
            && script->Run(context).ToLocal(&result)) {
            failures = result->Int32Value(context).FromMaybe(1);
        } else {
            v8::String::Utf8Value err(isolate, tryCatch.Exception());
            printf("Exception: %s\n", *err);
        }
    }

    if (g_DeletedLive) {
        printf("FAIL %d native objects deleted while their JS object was known\n",
               g_DeletedLive);
        failures++;
    } else {
        printf("ok   every native object was deleted after its JS object was "
               "found dead (%d)\n",
               g_Deleted);
    }

    isolate->Dispose();
    v8::V8::Dispose();
    v8::V8::DisposePlatform();
    delete params.array_buffer_allocator;

    printf("ok   %d native objects left when the isolate is gone\n", g_Alive);
    printf(failures ? "FAILED (%d)\n" : "PASSED\n", failures);

    return failures ? 1 : 0;
}
