/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Net/WebSocketClient.h"
#include "Core/Port.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <array>
#include <string>

#include <openssl/evp.h>

using Nidium::Core::Args;

#define NIDIUM_WEBSOCKET_KEY_BYTES 16

namespace Nidium {
namespace Net {

// {{{ Callbacks
static void nidium_ws_connected(ape_socket *s, ape_global *ape, void *arg)
{
    static_cast<WebSocketClient *>(arg)->onConnected();
}

static void nidium_ws_read_handshake(
    ape_socket *s, const uint8_t *data, size_t len, ape_global *ape, void *arg)
{
    static_cast<WebSocketClient *>(arg)->onDataHandshake(data, len);
}

static void nidium_ws_read_ws(
    ape_socket *s, const uint8_t *data, size_t len, ape_global *ape, void *arg)
{
    static_cast<WebSocketClient *>(arg)->onDataWS(data, len);
}

static void nidium_ws_disconnect(ape_socket *s, ape_global *ape, void *arg)
{
    static_cast<WebSocketClient *>(arg)->onClose();
}

static void nidium_on_ws_client_frame(websocket_state *state,
                                      const unsigned char *data,
                                      ssize_t length,
                                      int binary)
{
    ape_socket *sock = state->socket;

    if (sock == NULL) {
        return;
    }

    WebSocketClient *con = static_cast<WebSocketClient *>(sock->ctx);

    if (con == NULL) {
        return;
    }

    con->onFrame(reinterpret_cast<const char *>(data), length, (bool)binary);
}
// }}}

// {{{ WebSocketClient
WebSocketClient::WebSocketClient(uint16_t port,
                                 const char *url,
                                 const char *host)
    : HTTPParser(kType_Response), m_Socket(NULL), m_Port(port), m_SSL(false)
{
    m_Host = strdup(host);
    m_URL  = strdup(url);


    auto rdata = Core::Utils::RandBytes<NIDIUM_WEBSOCKET_KEY_BYTES>();

    /* 24 characters and the final 0 */
    EVP_EncodeBlock(reinterpret_cast<unsigned char *>(m_HandShakeKey),
                    &rdata[0], NIDIUM_WEBSOCKET_KEY_BYTES);

    m_ComputedKey = ape_ws_compute_key(m_HandShakeKey, strlen(m_HandShakeKey));

    /* Nothing to release until a connection made something of it */
    ape_ws_init(&m_WSState, 1);
}

bool WebSocketClient::setHeader(const char *name, const char *value)
{
    if (!HTTPHeaders::IsValidName(name, strlen(name))
        || !HTTPHeaders::IsValidValue(value, strlen(value))
        || strncasecmp(name, "sec-websocket-", 14) == 0) {
        return false;
    }

    for (const char *own : { "host", "connection", "upgrade", "content-length",
                             "transfer-encoding" }) {
        if (strcasecmp(name, own) == 0) {
            return false;
        }
    }

    m_Headers += std::string(name) + ": " + value + "\r\n";

    return true;
}

bool WebSocketClient::setProtocols(const char *protocols)
{
    if (protocols[0] == '\0'
        || !HTTPHeaders::IsValidValue(protocols, strlen(protocols))) {
        return false;
    }

    m_Headers += std::string("Sec-WebSocket-Protocol: ") + protocols + "\r\n";

    return true;
}

bool WebSocketClient::connect(bool ssl, ape_global *ape, bool verifyCertificate)
{
    if (m_Socket) {
        return false;
    }

    m_Socket
        = APE_socket_new(ssl ? APE_SOCKET_PT_SSL : APE_SOCKET_PT_TCP, 0, ape);

    if (m_Socket == NULL) {
        return false;
    }

    m_SSL = ssl;
    APE_socket_set_verify(m_Socket, verifyCertificate);

    if (APE_socket_connect(m_Socket, m_Port, m_Host, 0) == -1) {
        /* The loop frees it */
        m_Socket = NULL;
        return false;
    }

    m_Socket->callbacks.on_connected  = nidium_ws_connected;
    m_Socket->callbacks.on_read       = nidium_ws_read_handshake;
    m_Socket->callbacks.on_disconnect = nidium_ws_disconnect;
    m_Socket->callbacks.arg           = this;

    m_Socket->ctx = this;

    return true;
}

HTTPParser::HeadersAction WebSocketClient::onHTTPHeaders()
{
    uint16_t status = this->getStatusCode();

    /* "103 Early Hints"... : the response follows */
    if (status >= 100 && status < 200 && status != 101) {
        return kHeaders_Continue;
    }

    const char *swa = this->getHeader("sec-websocket-accept");

    /* Check handshake key integrity */
    if (status != 101 || swa == NULL || strcmp(swa, m_ComputedKey) != 0
        || !this->isUpgrade()) {
        return kHeaders_Refuse;
    }

    m_HandShakeDone = true;

    return kHeaders_Continue;
}

void WebSocketClient::write(uint8_t *data, size_t len, bool binary)
{
    if (!m_Socket || !m_HandShakeDone) return;

    ape_ws_write(&m_WSState, data, len, binary, APE_DATA_COPY);
}

void WebSocketClient::close()
{
    if (!m_Socket) return;

    if (!m_HandShakeDone) {
        /*
            Nothing to say to the server yet, and the end of its handshake can
            come before the socket closes : the connection never opens.
            onClose() comes later, not from here.
        */
        m_Socket->callbacks.on_connected = NULL;
        m_Socket->callbacks.on_read      = NULL;
        APE_socket_shutdown_delay(m_Socket, 0);
        return;
    }

    ape_ws_close(&m_WSState);
}

void WebSocketClient::ping()
{
    if (!m_Socket || !m_HandShakeDone) return;

    ape_ws_ping(&m_WSState);
}

WebSocketClient::~WebSocketClient()
{
    free(m_Host);
    free(m_URL);
    free(m_ComputedKey);
    if (m_Socket) {
        // ape_ws_close(websocket_state *state);
        APE_socket_remove_callbacks(m_Socket);
        APE_socket_shutdown_now(m_Socket);
    }

    /* A frame or a message the server didn't end */
    ape_ws_release(&m_WSState);
}
// }}}

// {{{ WebSocketClient events
void WebSocketClient::onConnected()
{
    ape_ws_release(&m_WSState);
    ape_ws_init(&m_WSState, 1);
    m_WSState.socket   = m_Socket;
    m_WSState.on_frame = nidium_on_ws_client_frame;

    /*
        Write http header
    */
    std::string request = "GET ";

    request += m_URL;
    request += " HTTP/1.1\r\nHost: ";

    /* An IPv6 address is between brackets */
    if (strchr(m_Host, ':')) {
        request += "[" + std::string(m_Host) + "]";
    } else {
        request += m_Host;
    }

    if (m_Port != (m_SSL ? 443 : 80)) {
        request += ":" + std::to_string(m_Port);
    }

    request += "\r\n"
               "Connection: Upgrade\r\n"
               "Pragma: no-cache\r\n"
               "Upgrade: websocket\r\n"
               "Origin: file://\r\n"
               "Sec-WebSocket-Version: 13\r\n"
               "User-Agent: Mozilla/5.0 (Unknown arch) nidium/" NIDIUM_VERSION_STR
               " (nidium, like Gecko) nidium/" NIDIUM_VERSION_STR "\r\n"
               "Sec-WebSocket-Key: ";

    /*
        Send the handshake key
    */
    request += m_HandShakeKey;
    request += "\r\n" + m_Headers + "\r\n";

    /* Copied if it can't be sent at once */
    APE_socket_write(m_Socket, const_cast<char *>(request.data()),
                     request.size(), APE_DATA_COPY);
}

void WebSocketClient::onDataHandshake(const uint8_t *data, size_t len)
{
    const char *cdata = reinterpret_cast<const char *>(data);
    size_t off        = 0;

    while (off < len) {
        size_t used   = 0;
        Status status = this->parse(cdata + off, len - off, &used);

        off += used;

        if (status == kStatus_NeedMore) {
            return;
        }

        if (status == kStatus_Message && this->getStatusCode() >= 100
            && this->getStatusCode() < 200) {
            /* An interim response */
            continue;
        }

        if (status != kStatus_Upgrade || !m_HandShakeDone) {
            /* Not a server of WebSockets, or not the one that got our key */
            if (m_Socket) {
                APE_socket_shutdown_now(m_Socket);
            }

            return;
        }

        m_Socket->callbacks.on_read = nidium_ws_read_ws;

        Args args;
        args[0].set(this);

        this->fireEventSync<WebSocketClient>(
            WebSocketClient::kEvents_ClientConnect, args);

        /* The first frames can come with the end of the handshake */
        if (off < len && m_Socket) {
            this->onDataWS(data + off, len - off);
        }

        return;
    }
}

void WebSocketClient::onDataWS(const uint8_t *data, size_t len)
{
    ape_ws_process_frame(&m_WSState, (char *)(data), len);
}

void WebSocketClient::onFrame(const char *data, size_t len, bool binary)
{
    Args args;
    args[0].set(this);
    args[1].set((void *)(data));
    args[2].set(len);
    args[3].set(binary);

    this->fireEventSync<WebSocketClient>(WebSocketClient::kEvents_ClientFrame,
                                     args);
}

void WebSocketClient::onClose()
{
    const char *error = APE_socket_get_verify_error(m_Socket);

    if (error) {
        ndm_logf(NDM_LOG_ERROR, "WebSocketClient",
                 "Invalid certificate for %s : %s", m_Host, error);
    }

    m_Socket = NULL;

    Args args;
    args[0].set(this);

    this->fireEventSync<WebSocketClient>(WebSocketClient::kEvents_ClientClose,
                                     args);
}
// }}}

} // namespace Net
} // namespace Nidium
