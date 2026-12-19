---
title: C++ to JavaScript Binding
description: "Binding between javascript en nidium"
---

# C++ to JavaScript Binding

## Basic concept

`ClassMapper<T>` is a class template built in nidium that helps creating mapping between C++ classes and exposed Javascript classes.  

It provides a way to map constructor, methods, getter and setter in a 1:1 manner between the two world.  

### Example

```cpp
class MyClass : public ClassMapper<MyClass>
{
public:
    static void RegisterObject(v8::Isolate *cx);

    static MyClass *Constructor(v8::Isolate *cx, JSCallArgs &args,
        v8::Local<v8::Object> obj);

    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    virtual ~MyClass() {}
    MyClass() {}
protected:
    /*
        Declare a JS method
    */
    NIDIUM_DECL_JSCALL(myMethod);

    /*
        Declare a JS property
    */
    NIDIUM_DECL_JSGETTER(myProperty);
};



void MyClass::RegisterObject(v8::Isolate *cx)
{
    /**
        Expose |MyClass| to the global scope
        Prototype is available through "MyClass.prototype"
    */
    MyClass::ExposeClass<1>(cx, "MyClass");
//                       ^-------,
//                               Minimum number of arguments
//                               for the Constructor
}

/**
    Called during a JS "var obj = new MyClass(param) call"
    Returning nullptr trigger a JS exception
    
    @param args  A list of arguments provided to the contructor
    @param obj   The JSObject corresponding to the instance
*/
MyClass *MyClass::Constructor(v8::Isolate *cx, JSCallArgs &args,
    v8::Local<v8::Object> obj)
{
    /**
        arguments are available in args() like a regular method call.
    */
    return new MyClass();
}

/**
    Called during a JS "obj.myMethod(param)" call
    Returning nullptr trigger a JS exception

    @param args  A list of arguments provided to method call
                 Return value is set via args.rval().setXXX()
*/
bool MyClass::JS_myMethod(v8::Isolate *cx, JSCallArgs &args)
{

    /*
        Convert the first argument as a string
    */
    v8::Local<v8::String> myparam = JSUtils::ToString(cx, args[0]);
    JSAutoByteString cmyparam;

    cmyparam.encodeUtf8(cx, myparam);

    printf("First argument is %s\n", cmyparam.ptr());

    /*
        Set the JavaScript value returned to "myMethod"
    */
    args.rval().setBoolean(true);

    /*
        No Exception
    */
    return true;
}

/**
    Called when accessing "obj.myProperty".

    @param vp  The value of "myProperty" to be returned.
               Set using vp.setXXX()
*/
bool MyClass::JSGetter_myProperty(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(42);

    return true;
}

/**
    Optional.
    List all the methods available on MyClass prototype

    CLASSMAPPER_FN arguments :
        1. Must be the name of the current C++ class
        2. The name of the method exposed to the JS
        3. Minimum number of arguments
*/
JSFunctionSpec *MyClass::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(MyClass, myMethod, 1),
        JS_FS_END
    };

    return funcs;
}

/**
    Optional.
    List all the properties available on MyClass prototype
*/
JSPropertySpec *MyClass::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_G(MyClass, myProperty),
        JS_PS_END
    };

    return props;
}
```

## Typed methods

A method that only needs its arguments doesn't have to convert them by hand: declare it with C++ parameters, and
list it with `CLASSMAPPER_FN_TYPED`. The arguments are converted from the types of the parameters, and what the
method returns is the result of the call.

```cpp
class MyClass : public ClassMapper<MyClass>
{
protected:
    void JS_moveTo(double x, double y);
    bool JS_contains(double x, double y);
    // |other| must be a MyClass object, |strict| can be left out
    int32_t JS_compare(MyClass &other, std::optional<bool> strict);
    // null and undefined are accepted, the context is given when it's the first parameter
    v8::Local<v8::Object> JS_wrap(v8::Isolate *cx, MyClass *other, v8::Local<v8::String> label);
};

JSFunctionSpec *MyClass::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN_TYPED(MyClass, moveTo),
        CLASSMAPPER_FN_TYPED(MyClass, contains),
        CLASSMAPPER_FN_TYPED(MyClass, compare),
        CLASSMAPPER_FN_TYPED(MyClass, wrap),
        JS_FS_END
    };

    return funcs;
}
```

| Parameter | Argument |
|---|---|
| `bool`, `int32_t`, `uint32_t`, `uint16_t`, `int64_t`, `float`, `double` | converted like JavaScript does (`"12"` is 12) |
| `v8::Local<v8::String>`, `v8::Local<v8::Object>`, `v8::Local<v8::Value>` | the value, rooted during the call |
| `MyClass &` | the native object of an instance of the class, "Invalid argument" for anything else |
| `MyClass *` | the same, null for `null` and `undefined` |
| `std::optional<T>` | an argument that can be left out, after the required ones |
| `v8::Isolate *` (first) | the context, not an argument |

The method returns nothing, a `bool`, a number, a `JSObject *`, a `JSString *` or a `v8::Local<v8::Value>`. A null object or
string is `null` for the script, unless the method left an exception pending: the call then fails. A method that
reports its own errors keeps the `v8::Isolate *cx, JSCallArgs &args` signature, and converts its arguments with
`ConvertArgs()`, which also picks the conversion from the type of each variable:

```cpp
bool MyClass::JS_myMethod(v8::Isolate *cx, JSCallArgs &args)
{
    double x, y;
    bool relative = false;
    v8::Local<v8::String> name;

    // 3 arguments are required, |relative| keeps its value when it's not given
    if (!ConvertArgs(cx, args, 3, &x, &y, &name, &relative)) {
        return false;
    }
    ...
}
```

## GC Rooting and object lifetime

ClassMapper provides two different ways to handle the lifetime of instantiated objects.  

The default behavior is to let the JS garbage collector handles the destruction of the object. That is, when the object become unreachable from the JS code, the JS engine will finalize the underlying `JSObject` and ClassMapper will `delete` the C++ instance.  

### Example of GC controlled lifetime

```javascript
function foobar()
{
    var x = new MyClass("hello");

    // After foobar() has returned, |x| becomes unreachable
    // and is marked for deletion by the garbage collector.
    // The C++ destructor ~MyClass() is then automatically called.
}

foobar();
```

However it's also possible for a ClassMapper instance to takeover the ownership of the object and controls its lifetime.  
Let's say you have some internal pending operation on your C++ object and you don't want the GC to delete the instance for you.  

The only thing you need to do is to call `root()` on your C++ instance.  

### Example of C++ controlled lifetime

```cpp
MyClass *MyClass::Constructor(v8::Isolate *cx, JSCallArgs &args,
    v8::Local<v8::Object> obj)
{
    MyClass *myclass = new MyClass();
    myclass->root(); // Tells the JS engine to keep a
                     // reference to the underlying JSObject.
    return myclass();
}
```

```javascript
function foobar()
{
    var x = new MyClass("hello");

    // After foobar() has returned, |x| becomes unreachable to the JavaScript code.
    // However, |x| was internally maked as
    // reachable by calling |myclass->root()| meanings 
    // it's still reachable by C++
}

foobar();
```

It's now up to the C++ to call either `unroot()` on the instance or directly `delete` the object.

## Non constructible Class

It's possible that a JS class is not constructible by the end-user but only by the C++.  

For instance, imagine a `Socket` class (which is constructible), where an instance of `SocketClientConnection` is passed as a callback argument when a connection is established.  
In that case, the user doesn't have to create the instance manually.

```javascript
var socket = new Socket(8080).listen();
socket.onaccept = function(client) {
    // client is an instance of SocketClientConnection
}
```

It's however possible for the user to change the prototype of `SocketClientConnection`, so we need to expose this Class to the JavaScript but disallow its constructor.


```javascript
// Error Uncaught TypeError: Illegal constructor(…)
var test = new SocketClientConnection();
```

```javascript
/** Extending the prototype through
    the exposed Class is possible.
*/

SocketClientConnection.prototype.foo = 42;

var socket = new Socket(8080).listen();
socket.onaccept = function(client) {
    console.log(client.foo); // 42
}
```

In order to create a non constructible Class, the only thing you need is to omit the `Constructor` method in your C++ class (`static T *Constructor()`).

You can then create an instance from the C++ using `ClassMapper<T>::CreateObject()`.

```cpp
MyClass *myclass = new MyClass();
v8::Local<v8::Object> jinstance = MyClass::CreateObject(m_Cx, myclass);
```

## Relationship between `JSObject` and C++ instance

Because `ClassMapper<T>` maps a JS Class to a C++ Class, there is a close relationship between a `JSObject` and its C++ mapped object.

You can easily retrieve a `JSObject` from a `ClassMapper<T>` instance and Vice versa.

### Get a C++ object from a JSObject

`ClassMapper<T>::GetInstance(v8::Local<v8::Object>)` returns the mapped C++ object if existing. Otherwise returns `nullptr`

```cpp
MyClass *myclass = MyClass::GetInstance(a_js_object);
if (myclass != nullptr) {

}
```

### Get a JSObject from a C++ object

```cpp
v8::Local<v8::Object> my_js_object = myclass->getJSObject();
```

## Custom JSClass flags and properties

A default `JSClass *` is created per ClassMapper<T> variant (but has the same address for different instance of the same variant).  

It's possible to pass over custom flags (`.flags` field of `struct JSClass`) via `ClassMapper<T>::ExposeClass` third argument.

```cpp
void MyClass::RegisterObject(v8::Isolate *cx)
{
    MyClass::ExposeClass<1>(cx, "MyClass", JSCLASS_HAS_RESERVED_SLOTS(2));
}
```

Please note that it's not possible to use `JSCLASS_HAS_PRIVATE` because it's internally used and reserved by ClassMapper.

### Replacing the default JSClass entirely.

It's possible to replace the default JSClass by setting the static method `static JSClass *GetJSClass();` on your Class.

