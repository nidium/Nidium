/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef net_websocket_h__
#define net_websocket_h__

#include <ape_websocket.h>

#include "Net/HTTPServer.h"

namespace Nidium {
namespace Net {

#define WEBSOCKET_PING_INTERVAL 5000 /* ms */

class WebSocketServer : public HTTPServer
{
public:
    static const uint8_t EventID = 4;

    enum Events
    {
        kEvents_ServerConnect = 1,
        kEvents_ServerFrame,
        kEvents_ServerClose
    };

    WebSocketServer(uint16_t port, const char *ip = "0.0.0.0");

    virtual HTTPClientConnection *onClientConnect(ape_socket *client,
        ape_global *ape) override;

    /* A request that isn't the handshake of a WebSocket */
    virtual bool onRequest(HTTPClientConnection *client) override;
};

class WebSocketClientConnection : public HTTPClientConnection
{
public:
    WebSocketClientConnection(HTTPServer *httpserver, ape_socket *socket);
    ~WebSocketClientConnection();

    virtual void onFrame(const char *data, size_t len, bool binary);

    /* TODO: support "buffering" detection + ondrain()
        (need ape_websocket.c modification)
    */
    void write(unsigned char *data,
               size_t len,
               bool binary                      = false,
               ape_socket_data_autorelease type = APE_DATA_COPY);

    virtual void onHeaderEnded() override;
    virtual void onDisconnect(ape_global *ape) override;
    virtual bool onUpgrade(const char *to) override;
    virtual void onContent(const char *data, size_t len) override;

    virtual void setData(void *data)
    {
        m_Data = data;
    }
    virtual void *getData() const
    {
        return m_Data;
    }
    virtual void close() override;
    void ping();

    static int PingTimer(void *arg);

private:
    websocket_state m_WSState;
    bool m_Handshaked;
    uint64_t m_PingTimer;

    void *m_Data;
};

} // namespace Net
} // namespace Nidium

#endif
