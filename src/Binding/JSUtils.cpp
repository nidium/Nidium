/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSUtils.h"
#include "Binding/JSNode.h"
#include "Binding/ClassMapper.h"

#include <vector>

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <cmath>
#include <string>

#include "Binding/JSApi.h"

#include "Binding/NidiumJS.h"
#include "Binding/ThreadLocalContext.h"
#include "Core/Context.h"
#include "Core/Port.h"

namespace Nidium {
namespace Binding {

// {{{ JSAutoEntry
static thread_local unsigned int g_EntryDepth = 0;
static thread_local uint64_t g_EntryCount     = 0;

uint64_t JSAutoEntry::Count()
{
    return g_EntryCount;
}

JSAutoEntry::JSAutoEntry(v8::Isolate *cx) : m_Cx(cx)
{
    if (g_EntryDepth == 0) {
        g_EntryCount++;
    }

    g_EntryDepth++;
}

JSAutoEntry::~JSAutoEntry()
{
    if (g_EntryDepth == 1) {
        /*
            |g_EntryDepth| is still 1 : calls made by the jobs are nested.
            What a job throws is reported by the engine (JSUtils::ReportUncaught()
            through its message listener).
        */
        JSNode::RunJobs(m_Cx);

        NidiumJS::ReportUnhandledRejections(m_Cx);
    }

    g_EntryDepth--;
}

void JSAutoEntry::RunJobs(v8::Isolate *cx)
{
    if (g_EntryDepth != 0) {
        return;
    }

    /* The calls made by the jobs are nested, as under an entry */
    g_EntryDepth++;

    JSNode::RunJobs(cx);
    NidiumJS::ReportUnhandledRejections(cx);

    g_EntryDepth--;
}
// }}}

// {{{ Calls
bool JSUtils::CallFunctionValue(v8::Isolate *cx,
                                v8::Local<v8::Object> obj,
                                v8::Local<v8::Value> fval,
                                JSCallValues args,
                                v8::Local<v8::Value> *rval)
{
    if (!IsCallable(fval)) {
        return ThrowTypeError(cx, "The value is not a function");
    }

    JSAutoEntry entry(cx);
    /* What the call makes doesn't outlive it, but its result */
    v8::EscapableHandleScope scope(cx);

    v8::Local<v8::Value> recv
        = obj.IsEmpty() ? v8::Undefined(cx).As<v8::Value>() : obj.As<v8::Value>();
    v8::Local<v8::Value> ret;

    /*
        An argument that was never set is undefined, as it was in an array of
        rooted values : an empty handle isn't a value the engine can be given
    */
    std::vector<v8::Local<v8::Value>> filled;

    for (size_t i = 0; i < args.size(); i++) {
        if (args[i].IsEmpty()) {
            if (filled.empty()) {
                filled.assign(args.begin(), args.end());
            }
            filled[i] = v8::Undefined(cx);
        }
    }

    if (!filled.empty()) {
        args = JSCallValues(filled.data(), filled.size());
    }

    if (!fval.As<v8::Function>()
             ->Call(cx->GetCurrentContext(), recv, static_cast<int>(args.size()),
                    args.data())
             .ToLocal(&ret)) {
        return false;
    }

    if (rval) {
        *rval = scope.Escape(ret);
    }

    return true;
}

bool JSUtils::CallFunctionName(v8::Isolate *cx,
                               v8::Local<v8::Object> obj,
                               const char *name,
                               JSCallValues args,
                               v8::Local<v8::Value> *rval)
{
    v8::Local<v8::Value> fval;

    if (!GetProperty(cx, obj, name, &fval)) {
        return false;
    }

    if (!IsCallable(fval)) {
        return ThrowTypeError(
            cx, (std::string(name) + " is not a function").c_str());
    }

    return CallFunctionValue(cx, obj, fval, args, rval);
}
// }}}

// {{{ Errors
/* Whether some JS, or a native it called, runs : something an exception goes up to */
static bool HasCaller(v8::Isolate *cx)
{
    return v8::StackTrace::CurrentStackTrace(cx, 1)->GetFrameCount() > 0;
}

bool JSUtils::ParseJSON(v8::Isolate *cx,
                        v8::Local<v8::String> str,
                        v8::Local<v8::Value> *out)
{
    JSAutoCatch tc(cx);

    return v8::JSON::Parse(cx->GetCurrentContext(), str).ToLocal(out);
}

int &JSAutoCatch::Depth()
{
    static thread_local int depth = 0;

    return depth;
}

int &JSNativeScope::Depth()
{
    static thread_local int depth = 0;

    return depth;
}

bool JSUtils::Throw(v8::Isolate *cx, v8::Local<v8::Value> exception)
{
    if (exception.IsEmpty()) {
        exception = v8::Undefined(cx);
    }

    /*
        An exception thrown while nothing runs would stay in the isolate until
        the next call, which drops it : nobody would be told. A native called
        by a trampoline has a caller (JSNativeScope); for the other natives
        (generated bindings, modules), the stack says.
    */
    if (!cx->HasPendingException() && JSAutoCatch::Depth() == 0
        && JSNativeScope::Depth() == 0 && !HasCaller(cx)) {
        v8::HandleScope scope(cx);

        ReportUncaught(cx, exception, v8::Local<v8::Message>());

        return false;
    }

    cx->ThrowException(exception);

    return false;
}

static std::string FormatMessage(const char *format, va_list args)
{
    va_list copy;
    va_copy(copy, args);
    int len = vsnprintf(nullptr, 0, format, copy);
    va_end(copy);

    if (len <= 0) {
        return std::string();
    }

    std::string out(static_cast<size_t>(len), '\0');
    vsnprintf(&out[0], out.size() + 1, format, args);

    return out;
}

bool JSUtils::ReportError(v8::Isolate *cx, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    std::string message = FormatMessage(format, args);
    va_end(args);

    return Throw(cx, v8::Exception::Error(
                         NewString(cx, message.c_str(), message.length())));
}

bool JSArgsReportError(v8::Isolate *cx, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    std::string message = FormatMessage(format, args);
    va_end(args);

    return JSUtils::Throw(
        cx, v8::Exception::Error(
                JSUtils::NewString(cx, message.c_str(), message.length())));
}

void JSUtils::ReportWarning(v8::Isolate *cx, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    std::string message = FormatMessage(format, args);
    va_end(args);

    NidiumJS *js = NidiumJS::GetObject(cx);

    if (js) {
        js->getContext()->vlog("warning: %s\n", message.c_str());
    } else {
        fprintf(stderr, "warning: %s\n", message.c_str());
    }
}

bool JSUtils::ThrowTypeError(v8::Isolate *cx, const char *message)
{
    return Throw(cx, v8::Exception::TypeError(NewString(cx, message)));
}

bool JSUtils::ThrowRangeError(v8::Isolate *cx, const char *message)
{
    return Throw(cx, v8::Exception::RangeError(NewString(cx, message)));
}

bool JSUtils::ReportOutOfMemory(v8::Isolate *cx)
{
    return Throw(cx, v8::Exception::Error(Name(cx, "out of memory")));
}

/*
    Gives an exception nobody caught to the application : the "_onuncaught"
    function of the global object (what fires the "error" event of a window),
    with where |message| says it was thrown (file, line, column from 1).
    Returns true if it says the error is handled.
*/
static bool notifyUncaught(v8::Isolate *cx,
                           v8::Local<v8::Value> exception,
                           v8::Local<v8::Message> message,
                           v8::Local<v8::Object> promise)
{
    static thread_local bool notifying = false;

    if (notifying) {
        return false;
    }

    v8::Local<v8::Context> context = cx->GetCurrentContext();
    if (context.IsEmpty()) {
        return false;
    }

    /* What the hook throws is nobody's business */
    v8::TryCatch tc(cx);
    v8::Local<v8::Object> global = context->Global();
    v8::Local<v8::Value> hook;

    if (!global->Get(context, JSUtils::Name(cx, "_onuncaught")).ToLocal(&hook)
        || !hook->IsFunction()) {
        return false;
    }

    v8::Local<v8::Value> name = v8::String::Empty(cx);
    int line = 0, column = 0;

    if (!message.IsEmpty()) {
        v8::Local<v8::Value> resource = message->GetScriptResourceName();

        if (!resource.IsEmpty() && resource->IsString()) {
            name = resource;
        }

        line   = message->GetLineNumber(context).FromMaybe(0);
        column = line > 0 ? message->GetStartColumn(context).FromMaybe(-1) + 1 : 0;
    }

    v8::Local<v8::Value> args[5]
        = { exception, JSUtils::ObjectOrNullValue(cx, promise), name,
            v8::Integer::New(cx, line), v8::Integer::New(cx, column) };
    v8::Local<v8::Value> rval;

    notifying = true;
    // Not JSUtils::CallFunctionValue() : this is what its end calls
    bool ok
        = hook.As<v8::Function>()->Call(context, global, 5, args).ToLocal(&rval);
    notifying = false;

    return ok && rval->IsTrue();
}

void JSUtils::ReportUncaught(v8::Isolate *cx,
                             v8::Local<v8::Value> exception,
                             v8::Local<v8::Message> message,
                             v8::Local<v8::Object> promise)
{
    v8::HandleScope scope(cx);

    if (message.IsEmpty()) {
        message = v8::Exception::CreateMessage(cx, exception);
    }

    if (JSNode::Uncaught(cx, exception, promise) || notifyUncaught(cx, exception, message, promise)) {
        return;
    }

    /* Nothing of what follows may throw : it would be an exception to report */
    v8::TryCatch tc(cx);
    v8::Local<v8::Context> context = cx->GetCurrentContext();

    std::string text, filename, stack;
    int line = 0;

    if (!message.IsEmpty()) {
        JSAutoByteString bytes(cx, message->Get());
        if (bytes.ptr()) {
            text = bytes.ptr();
        }

        v8::Local<v8::Value> name = message->GetScriptResourceName();
        if (!name.IsEmpty() && name->IsString()) {
            JSAutoByteString cname(cx, name.As<v8::String>());
            if (cname.ptr()) {
                filename = cname.ptr();
            }
        }

        line = message->GetLineNumber(context).FromMaybe(0);
    }

    /* Syntax errors have no stack */
    if (!exception.IsEmpty() && exception->IsObject()) {
        v8::Local<v8::Value> val;

        if (exception.As<v8::Object>()
                ->Get(context, Name(cx, "stack"))
                .ToLocal(&val)
            && val->IsString()) {
            JSAutoByteString bytes(cx, val.As<v8::String>());
            if (bytes.ptr()) {
                stack = bytes.ptr();
            }
        }
    }

    reportError(cx, text.c_str(), filename.empty() ? nullptr : filename.c_str(),
                line, stack.empty() ? nullptr : stack.c_str());
}

bool JSUtils::Items(v8::Isolate *cx,
                    v8::Local<v8::Value> value,
                    std::vector<v8::Local<v8::Value>> *out,
                    bool *iterable)
{
    v8::Local<v8::Context> context = cx->GetCurrentContext();
    v8::Local<v8::Value> method, iterator, next;

    *iterable = false;

    if (!value->IsObject()) {
        return false;
    }

    if (!value.As<v8::Object>()->Get(context, v8::Symbol::GetIterator(cx)).ToLocal(&method)) {
        *iterable = true;
        return false;
    }

    if (!method->IsFunction()) {
        return false;
    }

    *iterable = true;

    if (!method.As<v8::Function>()->Call(context, value, 0, nullptr).ToLocal(&iterator)) {
        return false;
    }

    if (!iterator->IsObject()) {
        return ThrowTypeError(cx, "The iterator is not an object");
    }

    if (!iterator.As<v8::Object>()->Get(context, Name(cx, "next")).ToLocal(&next)) {
        return false;
    }

    if (!next->IsFunction()) {
        return ThrowTypeError(cx, "The iterator has no next() method");
    }

    for (;;) {
        /* Each value goes to the scope of the caller, the rest of a step doesn't */
        v8::EscapableHandleScope step(cx);
        v8::Local<v8::Value> result, done, item;

        if (!next.As<v8::Function>()->Call(context, iterator, 0, nullptr).ToLocal(&result)) {
            return false;
        }

        if (!result->IsObject()) {
            return ThrowTypeError(cx, "The result of an iterator is not an object");
        }

        if (!result.As<v8::Object>()->Get(context, Name(cx, "done")).ToLocal(&done)) {
            return false;
        }

        if (done->BooleanValue(cx)) {
            return true;
        }

        if (!result.As<v8::Object>()->Get(context, Name(cx, "value")).ToLocal(&item)) {
            return false;
        }

        out->push_back(step.Escape(item));
    }
}

bool JSUtils::Iterate(v8::Isolate *cx,
                      v8::Local<v8::Value> iterable,
                      const std::function<bool(v8::Local<v8::Value>)> &each)
{
    v8::HandleScope scope(cx);
    v8::Local<v8::Context> context = cx->GetCurrentContext();
    v8::Local<v8::Value> method, iterator, next;

    if (iterable->IsNullOrUndefined()) {
        return ThrowTypeError(cx, "The value is not iterable");
    }

    v8::Local<v8::Object> source;

    if (!iterable->ToObject(context).ToLocal(&source)
        || !source->Get(context, v8::Symbol::GetIterator(cx)).ToLocal(&method)) {
        return false;
    }

    if (!method->IsFunction()) {
        return ThrowTypeError(cx, "The value is not iterable");
    }

    if (!method.As<v8::Function>()->Call(context, iterable, 0, nullptr).ToLocal(&iterator)) {
        return false;
    }

    if (!iterator->IsObject()) {
        return ThrowTypeError(cx, "The iterator is not an object");
    }

    if (!iterator.As<v8::Object>()->Get(context, Name(cx, "next")).ToLocal(&next)) {
        return false;
    }

    if (!next->IsFunction()) {
        return ThrowTypeError(cx, "The iterator has no next() method");
    }

    for (;;) {
        v8::HandleScope step(cx);
        v8::Local<v8::Value> result, done, value;

        if (!next.As<v8::Function>()->Call(context, iterator, 0, nullptr).ToLocal(&result)) {
            return false;
        }

        if (!result->IsObject()) {
            return ThrowTypeError(cx, "The result of an iterator is not an object");
        }

        if (!result.As<v8::Object>()->Get(context, Name(cx, "done")).ToLocal(&done)) {
            return false;
        }

        if (done->BooleanValue(cx)) {
            return true;
        }

        if (!result.As<v8::Object>()->Get(context, Name(cx, "value")).ToLocal(&value)) {
            return false;
        }

        if (!each(value)) {
            /* As for...of does when its body leaves */
            v8::TryCatch tc(cx);
            v8::Local<v8::Value> close;

            if (iterator.As<v8::Object>()->Get(context, Name(cx, "return")).ToLocal(&close)
                && close->IsFunction()) {
                v8::Local<v8::Value> ignored;
                (void)close.As<v8::Function>()->Call(context, iterator, 0, nullptr).ToLocal(&ignored);
            }

            return false;
        }
    }
}

bool JSUtils::ReportIfNotFunction(v8::Isolate *cx, v8::Local<v8::Value> val)
{
    // Not every callable is a function (e.g. bound functions, Proxy)
    if (IsCallable(val)) {
        return true;
    }

    std::string name = "value";

    {
        /* A toString() that throws : the error is the one below */
        v8::TryCatch tc(cx);
        v8::Local<v8::String> str;

        if (val->ToString(cx->GetCurrentContext()).ToLocal(&str)) {
            JSAutoByteString fn(cx, str);
            if (fn.ptr()) {
                name = fn.ptr();
            }
        }
    }

    return ReportError(cx, "%s is not a function", name.c_str());
}
// }}}

// {{{ Strings
static bool IsUtf8(const char *str, size_t len)
{
    const unsigned char *p   = reinterpret_cast<const unsigned char *>(str);
    const unsigned char *end = p + len;

    while (p < end) {
        unsigned char c = *p;

        if (c < 0x80) {
            p++;
            continue;
        }

        size_t more;
        uint32_t cp, min;

        if ((c & 0xE0) == 0xC0) {
            more = 1;
            cp   = c & 0x1F;
            min  = 0x80;
        } else if ((c & 0xF0) == 0xE0) {
            more = 2;
            cp   = c & 0x0F;
            min  = 0x800;
        } else if ((c & 0xF8) == 0xF0) {
            more = 3;
            cp   = c & 0x07;
            min  = 0x10000;
        } else {
            return false;
        }

        if (static_cast<size_t>(end - p) <= more) {
            return false;
        }

        for (size_t i = 1; i <= more; i++) {
            if ((p[i] & 0xC0) != 0x80) {
                return false;
            }
            cp = (cp << 6) | (p[i] & 0x3F);
        }

        if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
            return false;
        }

        p += more + 1;
    }

    return true;
}

/* The longest string the engine has */
static bool FitsInString(size_t len)
{
    return len <= static_cast<size_t>(v8::String::kMaxLength);
}

v8::Local<v8::String>
JSUtils::NewString(v8::Isolate *cx, const char *str, size_t len)
{
    if (!str || len == 0 || !FitsInString(len)) {
        return v8::String::Empty(cx);
    }

    if (!IsUtf8(str, len)) {
        return NewStringLatin1(cx, str, len);
    }

    v8::Local<v8::String> out;

    if (!v8::String::NewFromUtf8(cx, str, v8::NewStringType::kNormal,
                                 static_cast<int>(len))
             .ToLocal(&out)) {
        return v8::String::Empty(cx);
    }

    return out;
}

v8::Local<v8::String> JSUtils::NewString(v8::Isolate *cx, const char *str)
{
    return NewString(cx, str, str ? strlen(str) : 0);
}

v8::Local<v8::String>
JSUtils::NewStringLatin1(v8::Isolate *cx, const char *str, size_t len)
{
    v8::Local<v8::String> out;

    if (!str || len == 0 || !FitsInString(len)
        || !v8::String::NewFromOneByte(cx,
                                       reinterpret_cast<const uint8_t *>(str),
                                       v8::NewStringType::kNormal,
                                       static_cast<int>(len))
                .ToLocal(&out)) {
        return v8::String::Empty(cx);
    }

    return out;
}

v8::Local<v8::String>
JSUtils::NewStringUTF16(v8::Isolate *cx, const char16_t *str, size_t len)
{
    v8::Local<v8::String> out;

    if (!str || len == 0 || !FitsInString(len)
        || !v8::String::NewFromTwoByte(cx,
                                       reinterpret_cast<const uint16_t *>(str),
                                       v8::NewStringType::kNormal,
                                       static_cast<int>(len))
                .ToLocal(&out)) {
        return v8::String::Empty(cx);
    }

    return out;
}

v8::Local<v8::String> JSUtils::Name(v8::Isolate *cx, const char *name)
{
    v8::Local<v8::String> out;

    if (!v8::String::NewFromUtf8(cx, name, v8::NewStringType::kInternalized)
             .ToLocal(&out)) {
        return v8::String::Empty(cx);
    }

    return out;
}

v8::Local<v8::String> JSUtils::NewStringWithEncoding(v8::Isolate *cx,
                                                     const char *buf,
                                                     size_t len,
                                                     const char *encoding)
{
    if (encoding != NULL && strcasecmp(encoding, "utf8") == 0) {
        v8::Local<v8::String> out;

        /* What isn't UTF-8 becomes U+FFFD */
        if (!buf || len == 0 || !FitsInString(len)
            || !v8::String::NewFromUtf8(cx, buf, v8::NewStringType::kNormal,
                                        static_cast<int>(len))
                    .ToLocal(&out)) {
            return v8::String::Empty(cx);
        }

        return out;
    }

    return NewStringLatin1(cx, buf, len);
}
// }}}

// {{{ Conversions
v8::Local<v8::String>
JSUtils::ToString(v8::Isolate *cx, v8::Local<v8::Value> val)
{
    v8::Local<v8::String> out;

    if (val.IsEmpty()) {
        return out;
    }

    if (val->IsString()) {
        return val.As<v8::String>();
    }

    (void)val->ToString(cx->GetCurrentContext()).ToLocal(&out);

    return out;
}

v8::Local<v8::Object>
JSUtils::ToObject(v8::Isolate *cx, v8::Local<v8::Value> val)
{
    v8::Local<v8::Object> out;

    if (val.IsEmpty()) {
        return out;
    }

    (void)val->ToObject(cx->GetCurrentContext()).ToLocal(&out);

    return out;
}

bool JSUtils::ToNumber(v8::Isolate *cx, v8::Local<v8::Value> val, double *out)
{
    return JSArg::To(cx, val, out);
}

bool JSUtils::ToInt32(v8::Isolate *cx, v8::Local<v8::Value> val, int32_t *out)
{
    return JSArg::To(cx, val, out);
}

bool JSUtils::ToUint32(v8::Isolate *cx, v8::Local<v8::Value> val, uint32_t *out)
{
    return JSArg::To(cx, val, out);
}

bool JSUtils::ToUint16(v8::Isolate *cx, v8::Local<v8::Value> val, uint16_t *out)
{
    return JSArg::To(cx, val, out);
}
// }}}

// {{{ Properties
bool JSUtils::GetProperty(v8::Isolate *cx,
                          v8::Local<v8::Object> obj,
                          const char *name,
                          v8::Local<v8::Value> *out)
{
    return obj->Get(cx->GetCurrentContext(), Name(cx, name)).ToLocal(out);
}

bool JSUtils::GetProperty(v8::Isolate *cx,
                          v8::Local<v8::Object> obj,
                          v8::Local<v8::Value> key,
                          v8::Local<v8::Value> *out)
{
    return obj->Get(cx->GetCurrentContext(), key).ToLocal(out);
}

bool JSUtils::SetProperty(v8::Isolate *cx,
                          v8::Local<v8::Object> obj,
                          const char *name,
                          v8::Local<v8::Value> val)
{
    return !obj->Set(cx->GetCurrentContext(), Name(cx, name), val).IsNothing();
}

bool JSUtils::SetProperty(v8::Isolate *cx,
                          v8::Local<v8::Object> obj,
                          v8::Local<v8::Value> key,
                          v8::Local<v8::Value> val)
{
    return !obj->Set(cx->GetCurrentContext(), key, val).IsNothing();
}

bool JSUtils::HasProperty(v8::Isolate *cx,
                          v8::Local<v8::Object> obj,
                          const char *name,
                          bool *found)
{
    return obj->Has(cx->GetCurrentContext(), Name(cx, name)).To(found);
}

bool JSUtils::DeleteProperty(v8::Isolate *cx,
                             v8::Local<v8::Object> obj,
                             const char *name)
{
    return !obj->Delete(cx->GetCurrentContext(), Name(cx, name)).IsNothing();
}

bool JSUtils::GetElement(v8::Isolate *cx,
                         v8::Local<v8::Object> obj,
                         uint32_t index,
                         v8::Local<v8::Value> *out)
{
    return obj->Get(cx->GetCurrentContext(), index).ToLocal(out);
}

bool JSUtils::SetElement(v8::Isolate *cx,
                         v8::Local<v8::Object> obj,
                         uint32_t index,
                         v8::Local<v8::Value> val)
{
    return !obj->Set(cx->GetCurrentContext(), index, val).IsNothing();
}

bool JSUtils::DefineProperty(v8::Isolate *cx,
                             v8::Local<v8::Object> obj,
                             const char *name,
                             v8::Local<v8::Value> val,
                             unsigned flags)
{
    int attributes = v8::None;

    if (!(flags & JSPROP_ENUMERATE)) {
        attributes |= v8::DontEnum;
    }
    if (flags & JSPROP_READONLY) {
        attributes |= v8::ReadOnly;
    }
    if (flags & JSPROP_PERMANENT) {
        attributes |= v8::DontDelete;
    }

    if (val.IsEmpty()) {
        val = v8::Undefined(cx);
    }

    bool defined;

    if (!obj->DefineOwnProperty(cx->GetCurrentContext(), Name(cx, name), val,
                                static_cast<v8::PropertyAttribute>(attributes))
             .To(&defined)) {
        return false;
    }

    if (!defined) {
        return ThrowTypeError(
            cx, (std::string("Can't define the property ") + name).c_str());
    }

    return true;
}

bool JSUtils::DefineElement(v8::Isolate *cx,
                            v8::Local<v8::Object> obj,
                            uint32_t index,
                            v8::Local<v8::Value> val)
{
    bool defined;

    if (!obj->CreateDataProperty(cx->GetCurrentContext(), index, val)
             .To(&defined)) {
        return false;
    }

    if (!defined) {
        return ThrowTypeError(cx, "Can't define the element");
    }

    return true;
}

bool JSUtils::DefineFunction(v8::Isolate *cx,
                             v8::Local<v8::Object> obj,
                             const char *name,
                             v8::FunctionCallback callback,
                             int nargs)
{
    v8::Local<v8::Function> fn;

    v8::Local<v8::String> fname = Name(cx, name);

    /* Its name is its data : what a native that is told which one it is reads */
    if (!v8::Function::New(cx->GetCurrentContext(), callback, fname, nargs,
                           v8::ConstructorBehavior::kThrow)
             .ToLocal(&fn)) {
        return false;
    }

    fn->SetName(fname);

    return DefineProperty(cx, obj, name, fn.As<v8::Value>(), 0);
}

bool JSUtils::DefineConstDoubles(v8::Isolate *cx,
                                 v8::Local<v8::Object> obj,
                                 const NidiumConstDoubleSpec *cds)
{
    for (; cds->name; cds++) {
        if (!DefineProperty(cx, obj, cds->name, cds->val,
                            JSPROP_READONLY | JSPROP_PERMANENT
                                | JSPROP_ENUMERATE)) {
            return false;
        }
    }

    return true;
}
// }}}

v8::Local<v8::Function> JSUtils::CompileFunction(v8::Isolate *cx,
                                                 const char *filename,
                                                 const char *body,
                                                 size_t len,
                                                 v8::Local<v8::Object> scope,
                                                 int line)
{
    v8::Local<v8::String> code;
    v8::Local<v8::Function> fn;

    if (!FitsInString(len)
        || !v8::String::NewFromUtf8(cx, body, v8::NewStringType::kNormal,
                                    static_cast<int>(len))
                .ToLocal(&code)) {
        ReportError(cx, "The source of the function is too long");
        return fn;
    }

    v8::ScriptOrigin origin(NewString(cx, filename ? filename : "(function)"),
                            line - 1);
    v8::ScriptCompiler::Source source(code, origin);

    (void)v8::ScriptCompiler::CompileFunction(cx->GetCurrentContext(), &source,
                                              0, nullptr,
                                              scope.IsEmpty() ? 0 : 1, &scope)
        .ToLocal(&fn);

    return fn;
}

// {{{ Structured clones
/*
    What is written : the bytes of the serializer of V8, or the source of a
    function, then one byte that tells which (V8 doesn't clone functions : one
    is only cloned when it's the value itself, not inside an object).

    An object V8 can't clone (one of a class exposed by nidium : anything with
    internal fields) is given to the addition of the NidiumJS given as closure
    (Frontend::Context has one), or becomes an empty object : a tag, then what
    the addition writes.
*/
static const uint8_t kCloneValue    = 'V';
static const uint8_t kCloneFunction = 'F';

// Max size of the source of a function in a structured clone
static const size_t kMaxFunctionSize = 64 * 1024 * 1024;

namespace {

class CloneWriter : public v8::ValueSerializer::Delegate
{
public:
    CloneWriter(v8::Isolate *cx, void *closure)
        : m_Cx(cx), m_Closure(closure), m_Serializer(cx, this)
    {
    }

    void ThrowDataCloneError(v8::Local<v8::String> message) override
    {
        JSUtils::Throw(m_Cx, v8::Exception::Error(message));
    }

    /*
        The objects of the classes of nidium are the ones the addition is
        asked for (V8 only takes for such the objects with embedder fields,
        which they don't have) : another one is cloned as an empty object,
        not as the properties it happens to have.
    */
    bool HasCustomHostObject(v8::Isolate *cx) override
    {
        return true;
    }

    v8::Maybe<bool> IsHostObject(v8::Isolate *cx,
                                 v8::Local<v8::Object> object) override
    {
        return v8::Just(JSCell::From(object, cx) != nullptr);
    }

    v8::Maybe<bool> WriteHostObject(v8::Isolate *cx,
                                    v8::Local<v8::Object> object) override
    {
        NidiumJS *js = static_cast<NidiumJS *>(m_Closure);
        WriteStructuredCloneOp op;

        if (js && (op = js->getWriteStructuredCloneAddition())) {
            if (op(cx, &m_Serializer, object, m_Closure)) {
                return v8::Just(true);
            }

            if (cx->HasPendingException()) {
                return v8::Nothing<bool>();
            }
        }

        m_Serializer.WriteUint32(NidiumJS::kSctag_Hidden);

        return v8::Just(true);
    }

    v8::ValueSerializer &serializer()
    {
        return m_Serializer;
    }

private:
    v8::Isolate *m_Cx;
    void *m_Closure;
    v8::ValueSerializer m_Serializer;
};

class CloneReader : public v8::ValueDeserializer::Delegate
{
public:
    CloneReader(v8::Isolate *cx,
                const uint8_t *data,
                size_t size,
                void *closure)
        : m_Closure(closure), m_Deserializer(cx, data, size, this)
    {
    }

    v8::MaybeLocal<v8::Object> ReadHostObject(v8::Isolate *cx) override
    {
        uint32_t tag;

        if (!m_Deserializer.ReadUint32(&tag)) {
            JSUtils::ReportError(cx, "Invalid object in serialized data");
            return v8::MaybeLocal<v8::Object>();
        }

        NidiumJS *js = static_cast<NidiumJS *>(m_Closure);
        ReadStructuredCloneOp op;

        if (tag >= NidiumJS::kSctag_Max && js
            && (op = js->getReadStructuredCloneAddition())) {
            v8::Local<v8::Object> obj = op(cx, &m_Deserializer, tag, m_Closure);

            if (obj.IsEmpty() && !cx->HasPendingException()) {
                JSUtils::ReportError(cx, "Invalid object in serialized data");
            }

            return obj;
        }

        return v8::Object::New(cx);
    }

    v8::ValueDeserializer &deserializer()
    {
        return m_Deserializer;
    }

private:
    void *m_Closure;
    v8::ValueDeserializer m_Deserializer;
};

} // namespace

bool JSUtils::WriteStructuredClone(v8::Isolate *cx,
                                   v8::Local<v8::Value> val,
                                   uint64_t **data,
                                   size_t *nbytes,
                                   void *closure)
{
    *data   = nullptr;
    *nbytes = 0;

    v8::HandleScope scope(cx);
    v8::Local<v8::Context> context = cx->GetCurrentContext();

    /* Serialize function into a string */
    if (val->IsFunction()) {
        v8::Local<v8::Function> fun = val.As<v8::Function>();
        v8::Local<v8::String> source;

        // Bound functions and proxies are callable, but have no source
        if (val->IsProxy() || !fun->GetBoundFunction()->IsUndefined()) {
            return ReportError(cx,
                               "Bound functions and proxies can't be cloned");
        }

        if (!fun->FunctionProtoToString(context).ToLocal(&source)) {
            return false;
        }

        JSAutoByteString cfunc(cx, source);
        if (!cfunc.ptr()) {
            return ReportOutOfMemory(cx);
        }

        size_t flen = cfunc.length();
        if (flen > kMaxFunctionSize) {
            return ReportError(cx, "The function is too big to be cloned");
        }

        uint8_t *out = static_cast<uint8_t *>(malloc(flen + 1));
        if (!out) {
            return ReportOutOfMemory(cx);
        }

        memcpy(out, cfunc.ptr(), flen);
        out[flen] = kCloneFunction;

        *data   = reinterpret_cast<uint64_t *>(out);
        *nbytes = flen + 1;

        return true;
    }

    CloneWriter writer(cx, closure);

    writer.serializer().WriteHeader();

    bool ok;
    if (!writer.serializer().WriteValue(context, val).To(&ok) || !ok) {
        return false;
    }

    writer.serializer().WriteRawBytes(&kCloneValue, 1);

    /* Allocated with realloc() */
    std::pair<uint8_t *, size_t> buffer = writer.serializer().Release();

    *data   = reinterpret_cast<uint64_t *>(buffer.first);
    *nbytes = buffer.second;

    return true;
}

bool JSUtils::ReadStructuredClone(v8::Isolate *cx,
                                  const void *data,
                                  size_t nbytes,
                                  v8::Local<v8::Value> *val,
                                  void *closure)
{
    const uint8_t *bytes = static_cast<const uint8_t *>(data);

    if (!bytes || nbytes < 1) {
        return ReportError(cx, "Invalid structured clone data");
    }

    v8::EscapableHandleScope scope(cx);
    v8::Local<v8::Context> context = cx->GetCurrentContext();
    uint8_t kind                   = bytes[nbytes - 1];

    nbytes--;

    if (kind == kCloneFunction) {
        const char pre[] = "return (";
        const char end[]
            = ").apply(this, Array.prototype.slice.apply(arguments));";

        if (nbytes > kMaxFunctionSize) {
            return ReportError(cx, "Invalid function in serialized data");
        }

        std::string source = pre
                             + std::string(reinterpret_cast<const char *>(bytes),
                                           nbytes)
                             + end;

        /* What doesn't compile (a native function) is an empty object */
        v8::TryCatch tc(cx);
        v8::Local<v8::Function> fn = CompileFunction(
            cx, "(cloned function)", source.c_str(), source.length());

        if (fn.IsEmpty()) {
            *val = scope.Escape(v8::Object::New(cx).As<v8::Value>());
        } else {
            *val = scope.Escape(fn.As<v8::Value>());
        }

        return true;
    }

    if (kind != kCloneValue) {
        return ReportError(cx, "Invalid structured clone data");
    }

    CloneReader reader(cx, bytes, nbytes, closure);
    v8::Local<v8::Value> out;
    bool ok;

    if (!reader.deserializer().ReadHeader(context).To(&ok) || !ok
        || !reader.deserializer().ReadValue(context).ToLocal(&out)) {
        if (!cx->HasPendingException()) {
            ReportError(cx, "Invalid structured clone data");
        }

        return false;
    }

    *val = scope.Escape(out);

    return true;
}
// }}}

v8::Local<v8::ArrayBuffer> JSUtils::NewArrayBuffer(v8::Isolate *cx, size_t len)
{
    v8::Local<v8::ArrayBuffer> arr;

    if (!v8::ArrayBuffer::MaybeNew(
             cx, len, v8::BackingStoreInitializationMode::kZeroInitialized)
             .ToLocal(&arr)) {
        ReportOutOfMemory(cx);
    }

    return arr;
}

v8::Local<v8::ArrayBuffer>
JSUtils::NewArrayBufferWithCopiedContents(v8::Isolate *cx,
                                          size_t len,
                                          const void *data)
{
    v8::Local<v8::ArrayBuffer> arr;

    if (!v8::ArrayBuffer::MaybeNew(
             cx, len, v8::BackingStoreInitializationMode::kUninitialized)
             .ToLocal(&arr)) {
        ReportOutOfMemory(cx);
        return arr;
    }

    if (len) {
        memcpy(arr->Data(), data, len);
    }

    return arr;
}

// {{{ JSUtils
bool JSUtils::StrToJsval(v8::Isolate *cx,
                         const char *buf,
                         size_t len,
                         v8::Local<v8::Value> *ret,
                         const char *encoding)
{
    *ret = v8::Null(cx);

    if (encoding) {
        *ret = JSUtils::NewStringWithEncoding(cx, buf, len, encoding);
    } else {
        v8::Local<v8::ArrayBuffer> arrayBuffer
            = NewArrayBufferWithCopiedContents(cx, len, buf);

        if (arrayBuffer.IsEmpty()) {
            return false;
        }

        *ret = arrayBuffer;
    }

    return true;
}

char *JSUtils::CurrentJSCaller(v8::Isolate *cx)
{
    if (cx == NULL) {
        /* lookup in the TLS */
        NidiumJS *js = NidiumJS::GetObject();
        if (!js || (cx = js->getJSContext()) == NULL) {
            return NULL;
        }
    }

    v8::HandleScope scope(cx);
    v8::Local<v8::String> name
        = v8::StackTrace::CurrentScriptNameOrSourceURL(cx);

    if (name.IsEmpty() || name->Length() == 0) {
        return NULL;
    }

    JSAutoByteString af(cx, name);

    return af.ptr() ? strdup(af.ptr()) : NULL;
}

bool JSUtils::ValuePercent(v8::Isolate *cx,
                           v8::Local<v8::Value> val,
                           double *out)
{
    if (!val->IsString()) {
        if (!ToNumber(cx, val, out)) {
            *out = 0;
        }
        return false;
    }

    JSAutoByteString type(cx, val.As<v8::String>());
    if (!type.ptr()) {
        *out = 0;
        return false;
    }

    int len = type.length();

    *out = atof(type.ptr());

    return len >= 2 && type.ptr()[len - 1] == '%';
}
// }}}

// {{{ JSTransferable
bool JSTransferable::set(v8::Isolate *cx, v8::Local<v8::Value> val)
{
    uint64_t *data = nullptr;
    size_t bytes   = 0;

    if (!JSUtils::WriteStructuredClone(cx, val, &data, &bytes)) {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_DataLock);

    /* A value that was never read is replaced */
    free(m_Data);

    m_Data  = data;
    m_Bytes = bytes;

    return true;
}

bool JSTransferable::transfert()
{
    uint64_t *data;
    size_t bytes;

    {
        std::lock_guard<std::mutex> lock(m_DataLock);

        data  = m_Data;
        bytes = m_Bytes;

        m_Data  = NULL;
        m_Bytes = 0;
    }

    if (!data) {
        return true;
    }

    v8::Local<v8::Value> val;
    bool ok = JSUtils::ReadStructuredClone(m_DestCx, data, bytes, &val);

    free(data);

    if (ok) {
        m_Val.Reset(m_DestCx, val);
        m_HasVal = true;
    } else {
        m_Val.Reset();
        m_HasVal = false;
    }

    return ok;
}

JSTransferable::~JSTransferable()
{
    free(m_Data);
}

v8::Local<v8::Value> JSTransferable::get()
{
    bool pending;

    {
        std::lock_guard<std::mutex> lock(m_DataLock);
        pending = m_Data != nullptr;
    }

    if (pending) {
        v8::Context::Scope cs(NidiumLocalContext::Get()->getMainContext());

        if (!this->transfert()) {
            return v8::Null(m_DestCx);
        }
    }

    if (m_Val.IsEmpty()) {
        return v8::Undefined(m_DestCx);
    }

    return m_Val.Get(m_DestCx);
}

bool JSTransferableFunction::set(v8::Isolate *cx, v8::Local<v8::Value> val)
{
    if (!val->IsNull() && !JSUtils::IsCallable(val)) {
        return false;
    }

    return JSTransferable::set(cx, val);
}

bool JSTransferableFunction::call(v8::Local<v8::Object> obj,
                                  JSCallValues params,
                                  v8::Local<v8::Value> *rval)
{
    v8::Context::Scope cs(NidiumLocalContext::Get()->getMainContext());

    v8::Local<v8::Value> fn = this->get();

    if (fn->IsNullOrUndefined()) {
        return false;
    }

    return JSUtils::CallFunctionValue(m_DestCx, obj, fn, params, rval);
}
// }}}

} // namespace Binding
} // namespace Nidium

// {{{ JSCallArgs
bool JSCallArgs::requireAtLeast(v8::Isolate *cx,
                                const char *name,
                                unsigned required) const
{
    if (length() >= required) {
        return true;
    }

    return Nidium::Binding::JSUtils::ThrowTypeError(
        cx, (std::string(name) + ": At least " + std::to_string(required)
             + " argument" + (required > 1 ? "s" : "") + " required, but only "
             + std::to_string(length()) + " passed")
                .c_str());
}
// }}}
