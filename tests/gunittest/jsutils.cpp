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

