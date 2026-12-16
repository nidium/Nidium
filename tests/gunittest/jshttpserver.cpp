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
#include <Binding/JSHTTPServer.h>

NIDIUMJS_FIXTURE(JSHTTPServer)

TEST_F(JSHTTPServer, Simple)
{
    bool success;

    v8::Local<v8::Object> globObj = njs->m_Cx->GetCurrentContext()->Global();
    v8::Local<v8::Value> rval = v8::Undefined(njs->m_Cx);

    Nidium::Binding::JSHTTPServer::RegisterObject(njs->m_Cx);

    success = Nidium::Binding::JSUtils::GetProperty(njs->m_Cx, globObj, "HTTPServer", &rval);
    EXPECT_TRUE(success == true);
    EXPECT_TRUE(rval->IsUndefined() == false);
}

/*
TEST_F(JSServer, Connection)
{
    ape_global * g_ape = APE_init();
    Nidium::Binding::NidiumJS njs(g_ape);
    ape_socket *socket = APE_socket_new(APE_SOCKET_PT_TCP, 0, g_ape);
    v8::Local<v8::Value> args;
    v8::Local<v8::Object> ret = JS_NewObjectForConstructor(cx, &HTTPServer_class, args);
    Nidium::Binding::JSHTTPServer server(ret, 8080, "0.0.0.0");
    Nidium::Binding::JSHTTPClientConnection conn(njs->m_Cx, &server, socket);
    EXPECT_EQ(conn.getHTTPServer(), &server);

    APE_destroy(g_ape);
}
*/

TEST_F(JSHTTPServer, Server)
{
    Nidium::Binding::JSHTTPServer lis(8080, "127.0.0.1");

    EXPECT_EQ(lis.getPort(), 8080);
    EXPECT_TRUE(strcmp(lis.getIP(), "127.0.0.1") == 0);
}

