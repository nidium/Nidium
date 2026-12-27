/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <stdlib.h>
#include <string.h>

#include "unittest.h"

#include <ape_netlib.h>
#include <Core/Context.h>
#include <Binding/JSUtils.h>

#include <string>
#include <vector>

NIDIUMJS_FIXTURE(JSUtils)

TEST_F(JSUtils, String)
{
    const char *text = " .c89032 pg98u 2.dhu982 89";
    const char * te = text; //@TODO: encode as utf8;
    char target[32];
    bool success;

    memset(&target[0], '\0', sizeof(target));

    v8::Local<v8::Value> rval = v8::Undefined(njs->m_Cx);
    success = Nidium::Binding::JSUtils::StrToJsval(njs->m_Cx, text, strlen(text), &rval, "utf8");
    EXPECT_TRUE(success == true);
    v8::Local<v8::String> jstr = rval.As<v8::String>();
    {
        JSAutoByteString cstr(njs->m_Cx, jstr);
        EXPECT_TRUE(strcmp(te, cstr.ptr()) == 0);
    }

    success = Nidium::Binding::JSUtils::StrToJsval(njs->m_Cx, text, strlen(text), &rval, "asciiiiii");
    EXPECT_TRUE(success == true);
    jstr = rval.As<v8::String>();
    {
        JSAutoByteString cstr(njs->m_Cx, jstr);
        EXPECT_TRUE(strcmp(te, cstr.ptr()) == 0);
    }

    jstr = Nidium::Binding::JSUtils::NewStringWithEncoding(njs->m_Cx, text, strlen(text), "utf8");
    {
        JSAutoByteString cstr(njs->m_Cx, jstr);
        EXPECT_TRUE(strcmp(te, cstr.ptr()) == 0);
    }

    jstr = Nidium::Binding::JSUtils::NewStringWithEncoding(njs->m_Cx, text, strlen(text), "asciiiiii");
    {
        JSAutoByteString cstr(njs->m_Cx, jstr);
        EXPECT_TRUE(strcmp(te, cstr.ptr()) == 0);
    }
}


/* The bytes of the value of an expression, empty if it can't be cloned */
static std::vector<char> Clone(v8::Isolate *cx, const char *expression)
{
    using Nidium::Binding::JSUtils;

    Nidium::Binding::JSAutoCatch tc(cx);
    std::string body = std::string("return ") + expression;
    v8::Local<v8::Function> fn = JSUtils::CompileFunction(cx, "clone", body.c_str(), body.size());
    v8::Local<v8::Value> value;
    uint64_t *data = nullptr;
    size_t size    = 0;

    if (fn.IsEmpty() || !fn->Call(cx->GetCurrentContext(), v8::Undefined(cx), 0, nullptr).ToLocal(&value)) {
        ADD_FAILURE() << expression;
        return {};
    }
    if (!JSUtils::WriteStructuredClone(cx, value, &data, &size)) {
        return {};
    }

    std::vector<char> bytes(reinterpret_cast<char *>(data), reinterpret_cast<char *>(data) + size);
    free(data);

    return bytes;
}

TEST_F(JSUtils, StructuredCloneOfFunctions)
{
    v8::Isolate *cx = njs->m_Cx;
    v8::HandleScope scope(cx);
    std::vector<char> bytes = Clone(cx, "function(a) { return a + '\u00e9'; }");
    v8::Local<v8::Value> value, result, arg = v8::Integer::New(cx, 1);

    ASSERT_TRUE(Nidium::Binding::JSUtils::ReadStructuredClone(cx, bytes.data(), bytes.size(), &value));
    ASSERT_TRUE(value->IsFunction());
    ASSERT_TRUE(value.As<v8::Function>()
                    ->Call(cx->GetCurrentContext(), v8::Undefined(cx), 1, &arg)
                    .ToLocal(&result));
    EXPECT_STREQ(*v8::String::Utf8Value(cx, result), "1\u00e9");

    EXPECT_TRUE(Clone(cx, "(function() {}).bind(null)").empty());
    EXPECT_TRUE(Clone(cx, "({ foo: new Proxy(function() {}, {}) })").empty());
}

/* What DB reads from the disk : either is fine, a value or an error, as long as it doesn't crash */
TEST_F(JSUtils, StructuredCloneOfCorruptedData)
{
    v8::Isolate *cx = njs->m_Cx;
    int read        = 0;

    for (const char *expression : { "function() { return 1; }", "({ a: [1, '\\u00e9', new Map([[1, { c: 2 }]])], b: 'c' })" }) {
        v8::HandleScope scope(cx);
        const std::vector<char> bytes = Clone(cx, expression);

        ASSERT_FALSE(bytes.empty());

        for (size_t i = 0; i + sizeof(uint32_t) <= bytes.size(); i++) {
            for (uint32_t number : { 0u, 1u, 0x7fffffffu, 0xfffffff0u, 0xffffffffu }) {
                v8::HandleScope step(cx);
                Nidium::Binding::JSAutoCatch tc(cx);
                /* Its own allocation, of this size : ASan sees what is read past it */
                std::vector<char> copy(bytes);
                v8::Local<v8::Value> value;

                memcpy(copy.data() + i, &number, sizeof(number));
                read += Nidium::Binding::JSUtils::ReadStructuredClone(cx, copy.data(), copy.size(), &value);
            }
        }
    }

    EXPECT_GT(read, 0);
}
