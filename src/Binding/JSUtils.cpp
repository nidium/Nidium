/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSUtils.h"

#include <math.h>
#include <string.h>

#include <cmath>
#include <strings.h>

#include "Binding/JSApi.h"
#include <mozilla/Utf8.h>

#include "Binding/NidiumJS.h"
#include "Binding/ThreadLocalContext.h"
#include "Core/Context.h"

namespace Nidium {
namespace Binding {


// {{{ JSAutoEntry
static thread_local unsigned int g_EntryDepth = 0;
static thread_local uint64_t g_EntryCount     = 0;

uint64_t JSAutoEntry::Count()
{
    return g_EntryCount;
}

JSAutoEntry::JSAutoEntry(JSContext *cx) : m_Cx(cx)
{
    if (g_EntryDepth == 0) {
        // JS can't be executed with a pending exception. There is one if some C++
        // code failed without reporting it.
        JSUtils::ReportPendingException(cx);

        g_EntryCount++;
    }

    g_EntryDepth++;
}

JSAutoEntry::~JSAutoEntry()
{
    if (g_EntryDepth == 1) {
        JSUtils::ReportPendingException(m_Cx);

        // |g_EntryDepth| is still 1 : calls made by the jobs are nested
        js::RunJobs(m_Cx);

        JSUtils::ReportPendingException(m_Cx);
        NidiumJS::ReportUnhandledRejections(m_Cx);
    }

    g_EntryDepth--;
}
// }}}

bool JSUtils::CallFunctionValue(JSContext *cx,
                                JS::HandleObject obj,
                                JS::HandleValue fval,
                                const JS::HandleValueArray &args,
                                JS::MutableHandleValue rval)
{
    JSAutoEntry entry(cx);

    return JS_CallFunctionValue(cx, obj, fval, args, rval);
}

bool JSUtils::CallFunction(JSContext *cx,
                           JS::HandleObject obj,
                           JS::HandleFunction fun,
                           const JS::HandleValueArray &args,
                           JS::MutableHandleValue rval)
{
    JSAutoEntry entry(cx);

    return JS_CallFunction(cx, obj, fun, args, rval);
}

bool JSUtils::CallFunctionName(JSContext *cx,
                               JS::HandleObject obj,
                               const char *name,
                               const JS::HandleValueArray &args,
                               JS::MutableHandleValue rval)
{
    JSAutoEntry entry(cx);

    return JS_CallFunctionName(cx, obj, name, args, rval);
}

bool JSUtils::DefineConstDoubles(JSContext *cx,
                                 JS::HandleObject obj,
                                 const NidiumConstDoubleSpec *cds)
{
    for (; cds->name; cds++) {
        JS::RootedValue val(cx, JS::NumberValue(cds->val));

        if (!JS_DefineProperty(cx, obj, cds->name, val,
                               JSPROP_READONLY | JSPROP_PERMANENT
                                   | JSPROP_ENUMERATE)) {
            return false;
        }
    }

    return true;
}

/*
    Gives an exception nobody caught to the application : the "_onuncaught"
    function of the global object (what fires the "error" event of a window).
    Returns true if it says the error is handled.
*/
static bool notifyUncaught(JSContext *cx,
                           JS::HandleValue exception,
                           JS::HandleObject promise)
{
    static thread_local bool notifying = false;

    JS::RootedObject global(cx, JS::CurrentGlobalOrNull(cx));
    if (!global || notifying) {
        return false;
    }

    JS::RootedValue hook(cx);
    if (!JS_GetProperty(cx, global, "_onuncaught", &hook)) {
        JS_ClearPendingException(cx);
        return false;
    }

    if (!hook.isObject() || !JS::IsCallable(&hook.toObject())) {
        return false;
    }

    JS::RootedValueArray<2> args(cx);
    JS::RootedValue rval(cx);

    args[0].set(exception);
    args[1].setObjectOrNull(promise);

    if (!JS_WrapValue(cx, args[0]) || !JS_WrapValue(cx, args[1])) {
        JS_ClearPendingException(cx);
        return false;
    }

    notifying = true;
    // Not JSUtils::CallFunctionValue() : this is what its end calls
    bool ok = JS_CallFunctionValue(cx, global, hook, args, &rval);
    notifying = false;

    if (!ok) {
        JS_ClearPendingException(cx);
        return false;
    }

    return rval.isBoolean() && rval.toBoolean();
}

bool JSUtils::ReportPendingException(JSContext *cx, JS::HandleObject promise)
{
    if (!JS_IsExceptionPending(cx)) {
        return false;
    }

    JS::ExceptionStack stack(cx);
    if (!JS::StealPendingExceptionStack(cx, &stack)) {
        JS_ClearPendingException(cx);
        return false;
    }

    if (notifyUncaught(cx, stack.exception(), promise)) {
        return true;
    }

    JS::ErrorReportBuilder builder(cx);
    if (!builder.init(cx, stack, JS::ErrorReportBuilder::WithSideEffects)) {
        JS_ClearPendingException(cx);
        return false;
    }

    reportError(cx, builder.toStringResult().c_str(), builder.report());

    // Syntax errors have no stack
    JS::RootedString stackStr(cx);
    if (stack.stack()
        && JS::BuildStackString(cx, nullptr, stack.stack(), &stackStr, 4)) {
        JSAutoByteString bytes(cx, stackStr);
        NidiumJS *js = NidiumJS::GetObject(cx);

        if (js && bytes.length()) {
            js->getContext()->log(bytes.ptr());
        }
    }

    JS_ClearPendingException(cx);

    return true;
}

JSFunction *JSUtils::CompileFunction(JSContext *cx,
                                     JS::CompileOptions &options,
                                     const char *body,
                                     size_t len,
                                     JS::HandleObject scope)
{
    JS::EnvironmentChain envChain(cx, JS::SupportUnscopables::No);
    if (scope && !envChain.append(scope)) {
        return nullptr;
    }

    // The UTF-8 version of JS::CompileFunction() reads the bytes as latin1, so
    // characters outside of ASCII are broken (SpiderMonkey 153)
    size_t length;
    JS::UniqueTwoByteChars chars(
        JS::UTF8CharsToNewTwoByteCharsZ(cx, JS::UTF8Chars(body, len), &length,
                                        js::MallocArena)
            .get());
    if (!chars) {
        return nullptr;
    }

    JS::SourceText<char16_t> source;
    if (!source.init(cx, std::move(chars), length)) {
        return nullptr;
    }

    return JS::CompileFunction(cx, envChain, options, nullptr, 0, nullptr,
                               source);
}

static const JSErrorFormatString g_TypeErrorFormat
    = { "TypeError", "{0}", 1, JSEXN_TYPEERR };

static const JSErrorFormatString *TypeErrorFormat(void *, const unsigned)
{
    return &g_TypeErrorFormat;
}

bool JSUtils::ThrowTypeError(JSContext *cx, const char *message)
{
    JS_ReportErrorNumberUTF8(cx, TypeErrorFormat, nullptr, 0, message);

    return false;
}

bool JSUtils::WriteStructuredClone(JSContext *cx,
                                   JS::HandleValue val,
                                   uint64_t **data,
                                   size_t *nbytes,
                                   void *closure)
{
    // "DifferentProcess" guarantees that there are no pointers in the buffer
    JSStructuredCloneData buffer(JS::StructuredCloneScope::DifferentProcess);

    *data   = nullptr;
    *nbytes = 0;

    if (!JS_WriteStructuredClone(cx, val, &buffer,
                                 JS::StructuredCloneScope::DifferentProcess,
                                 JS::CloneDataPolicy(), NidiumJS::m_JsScc,
                                 closure, JS::UndefinedHandleValue)) {
        return false;
    }

    char *out = static_cast<char *>(malloc(buffer.Size()));
    if (!out) {
        JS_ReportOutOfMemory(cx);
        return false;
    }

    auto iter = buffer.Start();
    if (!buffer.ReadBytes(iter, out, buffer.Size())) {
        free(out);
        return false;
    }

    *data   = reinterpret_cast<uint64_t *>(out);
    *nbytes = buffer.Size();

    return true;
}

bool JSUtils::ReadStructuredClone(JSContext *cx,
                                  const void *data,
                                  size_t nbytes,
                                  JS::MutableHandleValue val,
                                  void *closure)
{
    JSStructuredCloneData buffer(JS::StructuredCloneScope::DifferentProcess);

    if (nbytes % sizeof(uint64_t) != 0) {
        JS_ReportErrorUTF8(cx, "Invalid structured clone data");
        return false;
    }

    if (!buffer.AppendBytes(static_cast<const char *>(data), nbytes)) {
        JS_ReportOutOfMemory(cx);
        return false;
    }

    return JS_ReadStructuredClone(cx, buffer, JS_STRUCTURED_CLONE_VERSION,
                                  JS::StructuredCloneScope::DifferentProcess,
                                  val, JS::CloneDataPolicy(),
                                  NidiumJS::m_JsScc, closure);
}

bool JSUtils::ReportIfNotFunction(JSContext *cx, JS::HandleValue val)
{
    // Not every callable is a JSFunction (e.g. bound functions, Proxy)
    if (val.isObject() && JS::IsCallable(&val.toObject())) {
        return true;
    }

    JS::RootedString str(cx, JS::ToString(cx, val));
    JSAutoByteString fn;
    if (str) {
        fn.encodeUtf8(cx, str);
    }

    JS_ReportErrorUTF8(cx, "%s is not a function", fn.ptr() ? fn.ptr() : "value");

    return false;
}

JSObject *JSUtils::NewArrayBufferWithCopiedContents(JSContext *cx,
        size_t len, const void *data)
{
    JS::RootedObject arr(cx, JS::NewArrayBuffer(cx, len));

    if (!arr) {
        JS_ReportOutOfMemory(cx);
        return nullptr;
    }

    JS::AutoCheckCannotGC nogc;
    bool shared;

    uint8_t *adata = JS::GetArrayBufferData(arr, &shared, nogc);

    memcpy(adata, data, len);

    return arr;
}

// {{{ JSUtils
bool JSUtils::StrToJsval(JSContext *cx,
                         const char *buf,
                         size_t len,
                         JS::MutableHandleValue ret,
                         const char *encoding)
{
    ret.setNull();

    if (encoding) {

        JS::RootedString str(
            cx, JSUtils::NewStringWithEncoding(cx, buf, len, encoding));
        if (!str) {
            ret.set(JS_GetEmptyStringValue(cx));
            return false;
        }

        ret.setString(str);

    } else {
        JS::RootedObject arrayBuffer(cx,
            NewArrayBufferWithCopiedContents(cx, len, buf));

        if (arrayBuffer == nullptr) {
            return false;
        }

        ret.setObject(*arrayBuffer);
    }

    return true;
}

char16_t *JSUtils::Utf8ToUtf16(JSContext *cx,
                               const char *str,
                               size_t len,
                               size_t *outputlen)
{
    return JS::LossyUTF8CharsToNewTwoByteCharsZ(cx, JS::UTF8Chars(str, len),
                                                outputlen, js::MallocArena)
        .get();
}

JSString *JSUtils::NewStringWithEncoding(JSContext *cx,
                                         const char *buf,
                                         size_t len,
                                         const char *encoding)
{

    if (encoding != NULL && strcasecmp(encoding, "utf8") == 0) {
        size_t jlen = 0;

        JS::UniqueTwoByteChars content(
            JSUtils::Utf8ToUtf16(cx, buf, len, &jlen));

        if (!content) {
            JS_ReportErrorUTF8(cx, "Could not decode string to utf8");
            return NULL;
        }

        return JS_NewUCString(cx, std::move(content), jlen);
    }

    return JS_NewStringCopyN(cx, buf, len);
}

JSString *JSUtils::NewString(JSContext *cx, const char *str, size_t len)
{
    JS::UTF8Chars chars(str, len);

    if (mozilla::IsUtf8(mozilla::Span(str, len))) {
        return JS_NewStringCopyUTF8N(cx, chars);
    }

    return JS_NewStringCopyN(cx, str, len);
}

JSString *JSUtils::NewString(JSContext *cx, const char *str)
{
    return NewString(cx, str, strlen(str));
}

char *JSUtils::CurrentJSCaller(JSContext *cx)
{
    if (cx == NULL) {
        /* lookup in the TLS */
        NidiumJS *js = NidiumJS::GetObject();
        if (!js || (cx = js->getJSContext()) == NULL) {
            return NULL;
        }
    }

    unsigned lineno;

    JS::AutoFilename af;
    if (!JS::DescribeScriptedCaller(&af, cx, &lineno) || !af.get()) {
        return NULL;
    }

    return strdup(af.get());
}


bool JSUtils::ValuePercent(JSContext *cx, JS::HandleValue val, double *out)
{
    if (!val.isString()) {
        if (!JS::ToNumber(cx, val, out)) {
            *out = 0;
        }
        return false;
    }

    JS::RootedString vpStr(cx, val.toString());
    JSAutoByteString type(cx, vpStr);
    int len = type.length();

    if (len >= 2 && type.ptr()[len-1] == '%') {
        *out = atof(type.ptr());
        return true;
    } else {
        *out = atof(type.ptr());
    }

    return false;
}

// }}}

// {{{ JSTransferable
bool JSTransferable::set(JSContext *cx, JS::HandleValue val)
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

    JS::RootedValue val(m_DestCx);
    bool ok = JSUtils::ReadStructuredClone(m_DestCx, data, bytes, &val);

    free(data);

    if (m_Val.initialized()) {
        m_Val = val;
    } else {
        m_Val.init(m_DestCx, val);
    }

    return ok;
}

JSTransferable::~JSTransferable()
{
    free(m_Data);
}

JS::Value JSTransferable::get()
{
    bool pending;

    {
        std::lock_guard<std::mutex> lock(m_DataLock);
        pending = m_Data != nullptr;
    }

    if (pending) {
        JSAutoRealm ar(m_DestCx, NidiumLocalContext::Get()->getMainGlobal());

        if (!this->transfert()) {
            return JS::NullValue();
        }
    }

    return m_Val.initialized() ? m_Val.get() : JS::UndefinedValue();
}

bool JSTransferableFunction::set(JSContext *cx, JS::HandleValue val)
{
    if (!val.isNull() && (!val.isObject()
                          || !JS::IsCallable(val.toObjectOrNull()))) {
        return false;
    }

    return JSTransferable::set(cx, val);
}

bool JSTransferableFunction::call(JS::HandleObject obj,
                                  JS::HandleValueArray params,
                                  JS::MutableHandleValue rval)
{
    JSAutoRealm ac(m_DestCx, NidiumLocalContext::Get()->getMainGlobal());

    this->get();

    if (!m_Val.initialized() || m_Val.get().isNullOrUndefined()) {
        return false;
    }

    return JSUtils::CallFunctionValue(m_DestCx, obj, m_Val, params, rval);
}


// }}}

} // namespace Binding
} // namespace Nidium
