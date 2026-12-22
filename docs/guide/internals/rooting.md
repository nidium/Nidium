---
title: Handles and lifetime
description: "How native code keeps references to JavaScript values, with V8 - nidium"
---

# Handles and lifetime

nidium's JavaScript engine is V8. C++ code always refers to JavaScript values through handles. The collector moves
objects and frees unreachable ones, so never keep a raw pointer to a JS value. There are three kinds of handles,
depending on how long they live.

## On the stack: `v8::Local<T>`

A `v8::Local<v8::Object>` (or `v8::String`, `v8::Value`...) lives as long as the `v8::HandleScope` it was made in.
A native function called from JavaScript uses the scope of its call, and a callback of the event loop uses the
scope of the loop's current turn, so neither has to open one. A loop that makes handles at each step opens its own
scope inside, or they pile up until the call returns.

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

An empty `Local` is not `undefined`: passing one to V8 crashes the process. If a value may be read before it's set,
initialize it with `v8::Undefined(cx)`. When V8 returns a `MaybeLocal`, it's empty if an exception was thrown:
check it (`ToLocal()`) and return `false`.

## In a native object: `JSHeap<T>`

When a native object keeps a JS value (a callback, the JS object of a child), it stores it in a `JSHeap<T>` (a
`v8::TracedReference`) and visits it in its `jsTrace()`. The value lives as long as the native object is reachable
from JavaScript, and no longer.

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

You don't have to do anything when an object moves. Never use the address of a JS object as a key: use
`GetIdentityHash()`, or keep the handle.

## A root: `JSPersistent<T>`

A `JSPersistent<T>` (a `v8::Global`) keeps its value alive until it's reset, even if nothing else refers to it. Use
it for values that must live without an owner in JavaScript, like the promise of a request that waits for the
network. A native object that waits for something calls `root()` (a persistent to itself) and `unroot()` when it's
done.

## The native object and its JS object

The JS object of a native object is bound to a small cell in V8's C++ heap, which traces the native object (its
`jsTrace()`) and deletes it when the JS object is collected. `m_Instance`, the JS object of a native object, is
weak: it reads as empty between the collection and the destructor, so check it in code that isn't called from
JavaScript (a message from another thread, a callback of the loop). Destructors run on the isolate's thread, in any
order: they must not use JavaScript or other native objects.

When a native object keeps others alive through plain C++ pointers (the nodes of a tree), it has to trace them in
its `jsTrace()`. Their class sets `kTracedByOthers` (each object then has a traced handle to its own JS object),
and the owner calls `child->traceInstance(trc)`. V8 marks while JavaScript runs, and doesn't trace an object twice.
So after making such a link, a native function calls `nativeLinked()` on the object whose `jsTrace()` follows it.
Otherwise, a child only reachable through the new link can be collected while the tree still refers to it. Setting
a `JSHeap` doesn't need this call: it notifies V8 by itself.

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

An isolate belongs to the thread that made it (the main thread, a `Thread`, the audio thread). Never use a handle
of one isolate in another: values are serialized to go from one to the other (`JSUtils::WriteStructuredClone()`,
`JSTransferable`).
