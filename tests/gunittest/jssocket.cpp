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
#include <Binding/JSSocket.h>

NIDIUMJS_FIXTURE(JSSocket)

TEST_F(JSSocket, Simple)
{
    bool success;

    v8::Local<v8::Object> globObj = njs->m_Cx->GetCurrentContext()->Global();
    v8::Local<v8::Value> rval = v8::Undefined(njs->m_Cx);

    Nidium::Binding::JSSocket::RegisterObject(njs->m_Cx);

    success = Nidium::Binding::JSUtils::GetProperty(njs->m_Cx, globObj, "Socket", &rval);
    EXPECT_TRUE(success == true);
    EXPECT_TRUE(rval->IsUndefined() == false);
}

TEST_F(JSSocket, Init)
{
    const char * host = "127.0.0.1";
    const uint16_t port = 1212;

    Nidium::Binding::JSSocket ns(njs->m_Cx, host, port);

    EXPECT_TRUE(ns.m_Socket == NULL);
    EXPECT_EQ(ns.m_Flags, 0);
    EXPECT_TRUE(ns.m_ParentServer == NULL);
    EXPECT_TRUE(strcmp(ns.m_Host, host) == 0);
    EXPECT_EQ(ns.m_Port, port);
    EXPECT_EQ(ns.m_LineBuffer.pos, 0);
    EXPECT_TRUE(ns.m_LineBuffer.data == NULL);
    EXPECT_TRUE(ns.m_Encoding == NULL);
}

