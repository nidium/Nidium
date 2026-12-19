---
title: Handles and lifetime
description: "What native code keeps of JavaScript, with V8 - nidium"
---

# Handles and lifetime

The engine of nidium is V8. What C++ holds of JavaScript is always a handle: the collector moves objects and frees
what nothing reaches, so native code never keeps a raw pointer to a JS value. There are three kinds of handles,
by how long they live.

## On the stack: `v8::Local<T>`

A `v8::Local<v8::Object>` (or `v8::String`, `v8::Value`...) lives as long as the `v8::HandleScope` it was made in. A
native called from JavaScript has the scope of its call, a callback of the event loop has the one of the turn of
the loop: neither opens one. A loop that makes handles at each step opens its own scope inside, or they pile up
until the call returns.

```cpp
bool MyClass::JS_names(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Array> list = JSUtils::NewArray(cx, m_Names.size());

    for (uint32_t i = 0; i < m_Names.size(); i++) {
        v8::HandleScope scope(cx);      // the string of each step goes with it
        v8::Local<v8::String> name = JSUtils::NewString(cx, m_Names[i].c_str());

        if (name.IsEmpty() || !list->Set(cx->GetCurrentContext(), i, name).FromMaybe(false)) {
            return false;
        }
    }

    args.rval().setObject(list);

    return true;
}
```

An empty `Local` is not `undefined`: given to V8, it crashes the process. A value that may be read before it's set
starts as `v8::Undefined(cx)`. What V8 gives back as a `MaybeLocal` is empty when an exception was thrown: check it
(`ToLocal()`) and return `false`.

## In a native object: `JSHeap<T>`

A native object that keeps a JS value (a callback, the JS object of a child) keeps a `JSHeap<T>` (a
`v8::TracedReference`) and visits it in its `jsTrace()`: the value lives as long as the native object is reachable
from JavaScript, and nothing more.

```cpp
class MyClass : public ClassMapper<MyClass>
{
public:
    void jsTrace(JSTracer *trc) override
    {
        m_Callback.trace(trc);
    }

private:
    JSHeap<v8::Function> m_Callback;
};
```

Nothing has to be done when an object moves. The address of a JS object is never a key: use
`GetIdentityHash()`, or keep the handle.

## A root: `JSPersistent<T>`

A `JSPersistent<T>` (a `v8::Global`) keeps its value alive whatever reaches it, until it's reset: for what must
live without an owner in JavaScript, as the promise of a request that waits for the network. A native object that
waits for something calls `root()` (a persistent to itself) and `unroot()` when it's done.

## The native object and its JS object

The JS object of a native object is bound to a small cell of the C++ heap of V8, which traces the native object
(its `jsTrace()`) and deletes it when the JS object is collected. `m_Instance`, the JS object of a native one, is
weak: it reads as empty between the collection and the destructor, so code reached without going through
JavaScript (a message of another thread, a callback of the loop) checks it. Destructors run on the thread of the
isolate, in any order: they use no JavaScript and no other native object.

A native object that keeps others alive through plain C++ pointers (the nodes of a tree) traces them in its
`jsTrace()`: their class sets `kTracedByOthers` (each object then has a traced handle of its own JS object), and the
owner calls `child->traceInstance(trc)`. V8 marks while JavaScript runs and doesn't trace again an object it already
traced, so a native that makes such a link calls `nativeLinked()` on the object whose `jsTrace()` follows it, after
linking: otherwise a child only reachable through that new link can be collected while the tree still has it.
Setting a `JSHeap` needs nothing: it tells V8 by itself.

```cpp
bool MyNode::JS_appendChild(v8::Isolate *cx, JSCallArgs &args)
{
    MyNode *child = args[0]->IsObject() ? MyNode::GetInstance(args[0].As<v8::Object>()) : nullptr;

    if (!child) {
        return JSUtils::ReportError(cx, "appendChild: a node is expected");
    }

    m_Children.push_back(child);
    this->nativeLinked();    // its jsTrace() reaches |child|

    return true;
}
```

## Threads

An isolate belongs to the thread that made it (the main one, a `Thread`, the thread of the audio). A handle of one
isolate is never used in another: values go from one to the other serialized (`JSUtils::WriteStructuredClone()`,
`JSTransferable`).
