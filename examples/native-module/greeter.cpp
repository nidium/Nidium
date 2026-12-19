/*
    The module "greeter" : what JavaScript imports (import greeter, { greet } from "greeter"). It's the link between
    JavaScript and the code of the application : it converts the values, and calls the functions of C (shout.c)
    and of Rust (rust/src/lib.rs).
*/
#include "Binding/NativeModule.h"
#include "Binding/JSUtils.h"

#include <string>

using namespace Nidium::Binding;

extern "C" void greeter_shout(char *text, size_t length);
#ifdef GREETER_RUST
extern "C" uint32_t greeter_words(const char *text, size_t length);
#endif

/* greet(name, loud) : "Hello, name", in capitals when |loud| */
static bool Greet(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> name = JSUtils::ToString(cx, args.get(0));

    if (name.IsEmpty()) {
        return false;
    }

    JSAutoByteString text(cx, name);
    std::string greeting = std::string("Hello, ") + (text.ptr() ? text.ptr() : "");

    if (args.get(1)->IsTrue()) {
        greeter_shout(greeting.data(), greeting.size());
    }

    v8::Local<v8::String> result = JSUtils::NewString(cx, greeting.c_str());

    if (result.IsEmpty()) {
        return false;
    }

    args.rval().setString(result);

    return true;
}

#ifdef GREETER_RUST
/* words(text) : how many words |text| has, counted by Rust */
static bool Words(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> text = JSUtils::ToString(cx, args.get(0));

    if (text.IsEmpty()) {
        return false;
    }

    JSAutoByteString bytes(cx, text);

    args.rval().setNumber(static_cast<double>(greeter_words(bytes.ptr(), bytes.length())));

    return true;
}
#endif

static const JSFunctionSpec functions[] = {
    JS_FN("greet", JSNativeCall<Greet>, 2, 0),
#ifdef GREETER_RUST
    JS_FN("words", JSNativeCall<Words>, 1, 0),
#endif
    JS_FS_END
};

/* Called once in each context that imports the module (the main one, a Thread, the audio), with what it exports */
static bool Register(v8::Isolate *cx, v8::Local<v8::Object> exports)
{
    return JSUtils::DefineFunctions(cx, exports, functions);
}

NIDIUM_JS_MODULE("greeter", Register)
