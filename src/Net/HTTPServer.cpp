/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#include <string>
#include <algorithm>

#include "Net/HTTPServer.h"
#include "Core/Utils.h"
#include "Binding/NidiumJS.h"
#include "Core/Port.h"

using Nidium::Core::Utils;

namespace Nidium {
namespace Net {

// {{{ Preamble
static const struct
{
    uint16_t code;
    const char *desc;
} HTTPCodes[] = { { 100, "Continue" },
                  { 101, "Switching Protocols" },
                  { 103, "Early Hints" },
                  { 200, "OK" },
                  { 201, "Created" },
                  { 202, "Accepted" },
                  { 203, "Non-Authoritative Information" },
                  { 204, "No Content" },
                  { 205, "Reset Content" },
                  { 206, "Partial Content" },
                  { 300, "Multiple Choices" },
                  { 301, "Moved Permanently" },
                  { 302, "Found" },
                  { 303, "See Other" },
                  { 304, "Not Modified" },
                  { 305, "Use Proxy" },
                  { 307, "Temporary Redirect" },
                  { 308, "Permanent Redirect" },
                  { 400, "Bad Request" },
                  { 401, "Unauthorized" },
                  { 402, "Payment Required" },
                  { 403, "Forbidden" },
                  { 404, "Not Found" },
                  { 405, "Method Not Allowed" },
                  { 406, "Not Acceptable" },
                  { 407, "Proxy Authentication Required" },
                  { 408, "Request Timeout" },
                  { 409, "Conflict" },
                  { 410, "Gone" },
                  { 411, "Length Required" },
                  { 412, "Precondition Failed" },
                  { 413, "Payload Too Large" },
                  { 414, "URI Too Long" },
                  { 415, "Unsupported Media Type" },
                  { 416, "Range Not Satisfiable" },
                  { 417, "Expectation Failed" },
                  { 418, "I'm a teapot" },
                  { 421, "Misdirected Request" },
                  { 422, "Unprocessable Content" },
                  { 425, "Too Early" },
                  { 426, "Upgrade Required" },
                  { 428, "Precondition Required" },
                  { 429, "Too Many Requests" },
                  { 431, "Request Header Fields Too Large" },
                  { 451, "Unavailable For Legal Reasons" },
                  { 500, "Internal Server Error" },
                  { 501, "Not Implemented" },
                  { 502, "Bad Gateway" },
                  { 503, "Service Unavailable" },
                  { 504, "Gateway Timeout" },
                  { 505, "HTTP Version Not Supported" },
                  { 507, "Insufficient Storage" },
                  { 511, "Network Authentication Required" },
                  { 0, NULL } };

/* "content-type" is written "Content-Type", as it always was */
static std::string HeaderName(const char *key)
{
    std::string name(key);
    char prev = '-';

    for (char &c : name) {
        if (prev == '-' && c >= 'a' && c <= 'z') {
            c -= 'a' - 'A';
        }
        prev = c;
    }

    return name;
}

/* |token| is one of the elements of a list ("keep-alive, Upgrade") */
static bool HasToken(const char *list, const char *token)
{
    size_t len = strlen(token);

    while (*list) {
        while (*list == ' ' || *list == '\t' || *list == ',') {
            list++;
        }

        const char *end = list;

        while (*end && *end != ',') {
            end++;
        }

        const char *last = end;

        while (last > list && (last[-1] == ' ' || last[-1] == '\t')) {
            last--;
        }

        if (static_cast<size_t>(last - list) == len
            && strncasecmp(list, token, len) == 0) {
            return true;
        }

        list = end;
    }

    return false;
}
// }}}

// {{{ Socket callbacks

static void nidium_socket_onaccept(ape_socket *socket_server,
                                   ape_socket *socket_client,
                                   ape_global *ape,
                                   void *socket_arg)
{
    HTTPServer *http = static_cast<HTTPServer *>(socket_server->ctx);

    if (http == NULL) {
        /* The server stopped as this client came */
        socket_client->ctx = NULL;
        APE_socket_shutdown_now(socket_client);

        return;
    }

    HTTPClientConnection *con = http->onClientConnect(socket_client, ape);
    socket_client->ctx        = con;

    if (con) {
        http->m_ClientConnections.insert({ con, con });
    }
}

static void nidium_socket_client_read(ape_socket *socket_client,
                                      const uint8_t *data,
                                      size_t len,
                                      ape_global *ape,
                                      void *socket_arg)
{
    HTTPClientConnection *con
        = static_cast<HTTPClientConnection *>(socket_client->ctx);
    if (!con) {
        return;
    }

    con->onRead(reinterpret_cast<const char *>(data), len, ape);
}

static void nidium_socket_client_disconnect(ape_socket *socket_client,
                                            ape_global *ape,
                                            void *socket_arg)
{
    HTTPClientConnection *con
        = static_cast<HTTPClientConnection *>(socket_client->ctx);
    if (!con) {
        return;
    }

    HTTPClientConnection::Disconnected(con, ape);
}

static void nidium_socket_client_drain(ape_socket *socket_client,
                                       ape_global *ape,
                                       void *socket_arg)
{
    HTTPClientConnection *con
        = static_cast<HTTPClientConnection *>(socket_client->ctx);
    if (!con) {
        return;
    }

    con->onDrain();
}

// }}}

// {{{ HTTPServer Implementation
HTTPServer::HTTPServer(uint16_t port, const char *ip, bool secure)
{
    ape_global *ape = Binding::NidiumJS::GetNet();
    m_Socket = APE_socket_new(secure ? APE_SOCKET_PT_SSL : APE_SOCKET_PT_TCP, 0,
                              ape);

    m_IP   = strdup(ip);
    m_Port = port;
}

bool HTTPServer::start(bool reuseport, int timeout)
{
    if (!m_Socket || m_Listening) {
        return false;
    }

    m_Socket->callbacks.on_connect    = nidium_socket_onaccept;
    m_Socket->callbacks.on_read       = nidium_socket_client_read;
    m_Socket->callbacks.on_disconnect = nidium_socket_client_disconnect;
    m_Socket->callbacks.on_message    = NULL; // no udp on http
    m_Socket->callbacks.on_drain      = nidium_socket_client_drain;
    m_Socket->callbacks.arg           = NULL;
    m_Socket->ctx                     = this;

    if (timeout) {
        APE_socket_setTimeout(m_Socket, timeout);
    }

    m_Listening = (APE_socket_listen(m_Socket, m_Port, m_IP, 1,
                                     static_cast<int>(reuseport))
                   != -1);

    return m_Listening;
}

void HTTPServer::stop()
{
    shutdownClients();

    /* The socket is freed once it's closed : it isn't ours anymore */
    if (m_Socket) {
        m_Socket->ctx = NULL;
        APE_socket_shutdown_now(m_Socket);

        m_Socket = NULL;
    }

    m_Listening = false;
}

void HTTPServer::shutdownClients()
{
    /*
        Once detached, a connection isn't notified when its socket is
        closed : nobody else would delete it, and its timer would use the
        socket after it's freed.
    */
    auto connections = std::move(m_ClientConnections);
    m_ClientConnections.clear();

    for (auto &pair : connections) {
        HTTPClientConnection *con = pair.second;

        con->dettach();
        con->destroy();
    }
}

HTTPServer::~HTTPServer()
{
    this->stop();
    free(m_IP);
}

HTTPClientConnection *HTTPServer::onClientConnect(ape_socket *client,
                                                  ape_global *ape)
{
    HTTPClientConnection *con = new HTTPClientConnection(this, client);

    this->onClientConnect(con);

    return con;
}

// }}}

// {{{ HTTPClientConnection Implementation

HTTPClientConnection::HTTPClientConnection(HTTPServer *httpserver,
                                           ape_socket *socket)
    : HTTPParser(kType_Request), m_Ctx(NULL), m_SocketClient(socket),
      m_HTTPServer(httpserver), m_Response(NULL), m_TimeoutTimer(0),
      m_ClientTimeoutMs(0), m_RequestsCount(0), m_MaxRequestsCount(0)
{
    m_LastAcitivty = Utils::GetTick(true);

    this->setMaxBodySize(httpserver->getMaxBodySize());
    this->setTimeout(httpserver->getClientTimeout());
}

void HTTPClientConnection::setTimeout(int val)
{
    ape_global *ape = Binding::NidiumJS::GetNet();

    m_ClientTimeoutMs = val < 0 ? 0 : val;

    if (m_TimeoutTimer) {
        APE_timer_clearbyid(ape, m_TimeoutTimer, 1);
        m_TimeoutTimer = 0;
    }

    /* No timer for a connection that is never timed out */
    if (m_ClientTimeoutMs) {
        m_TimeoutTimer = APE_timer_getid(APE_timer_create(
            ape, m_ClientTimeoutMs, HTTPClientConnection::CheckTimeout, this));
    }
}

int HTTPClientConnection::CheckTimeout(void *arg)
{
    HTTPClientConnection *con = static_cast<HTTPClientConnection *>(arg);

    /*
        Only a client that is waited for is timed out : not one whose
        response is being made, however long that takes.
    */
    if (con->m_Handling || con->m_Upgraded || con->m_Closing) {
        return 1000;
    }

    uint64_t elapsed = Utils::GetTick(true) - con->m_LastAcitivty;
    uint64_t timeout = con->m_ClientTimeoutMs;

    if (elapsed < timeout) {
        return std::max(static_cast<int>(timeout - elapsed), 10);
    }

    /* A request that stops in its middle is told so, an idle client isn't */
    if (con->inMessage()) {
        con->sendError(408);
    } else {
        con->m_Closing = true;
        con->shutdown();
    }

    return 1000;
}

int HTTPClientConnection::ReadBacklog(void *arg)
{
    HTTPClientConnection *con = static_cast<HTTPClientConnection *>(arg);

    con->m_BacklogTimer = 0;

    /* A client that still has a lot to read : onDrain() tries again */
    if (con->m_Handling || con->m_Closing || con->m_Backlog.empty()
        || (!con->inMessage() && con->outputBlocked())) {
        return 0;
    }

    std::string pending = std::move(con->m_Backlog);
    con->m_Backlog.clear();

    /* Can delete the connection */
    con->process(pending.data(), pending.size());

    return 0;
}

void HTTPClientConnection::onRead(const char *data, size_t len, ape_global *ape)
{
    m_LastAcitivty = Utils::GetTick(true);

    if (m_Upgraded) {
        /* What it leads to can destroy the connection, as a request can */
        m_Busy++;
        this->onContent(data, len);
        m_Busy--;

        if (!m_Busy && m_Destroyed) {
            delete this;
        }

        return;
    }

    if (m_Closing) {
        return;
    }

    if (m_Handling || !m_Backlog.empty()
        || (!this->inMessage() && this->outputBlocked())) {
        /*
            The request before isn't answered, or the client doesn't read
            what it was answered : this one waits, so that the responses
            are sent in the order of the requests, and that a client that
            asks without reading doesn't make the server keep responses
            for it without end
        */
        if (m_Backlog.size() + len > kMaxBacklog) {
            ndm_log(NDM_LOG_ERROR, "HTTPServer",
                    "A client sends requests without reading the responses : "
                    "closed");

            m_Closing = true;
            m_Backlog.clear();

            APE_socket_shutdown_now(m_SocketClient);

            return;
        }

        m_Backlog.append(data, len);

        if (!m_Handling) {
            this->scheduleBacklog();
        }

        return;
    }

    this->process(data, len);
}

bool HTTPClientConnection::outputBlocked() const
{
    return m_SocketClient
           && m_SocketClient->current_buffer_memory_bytes > kMaxPendingOutput;
}

/* Read the requests that wait, from the loop */
void HTTPClientConnection::scheduleBacklog()
{
    if (m_BacklogTimer || !m_SocketClient || m_Closing) {
        return;
    }

    m_BacklogTimer = APE_timer_getid(APE_timer_create(
        m_SocketClient->ape, 0, HTTPClientConnection::ReadBacklog, this));
}

/* Can delete the connection */
void HTTPClientConnection::onDrain()
{
    if (m_Response) {
        /* What it leads to can destroy the connection, as a request can */
        m_Busy++;
        m_Response->onDrain();
        m_Busy--;

        if (!m_Busy && m_Destroyed) {
            delete this;

            return;
        }
    }

    if (!m_Handling && !m_Backlog.empty()) {
        this->scheduleBacklog();
    }
}

/* Can delete the connection */
void HTTPClientConnection::process(const char *data, size_t len)
{
    size_t off = 0;

    m_Busy++;

    while (off < len && !m_Closing && !m_Destroyed) {
        if (m_Upgraded) {
            /* Not HTTP anymore */
            this->onContent(data + off, len - off);
            break;
        }

        if (!this->inMessage() && this->outputBlocked()) {
            /* Not before the client read what it has : see onDrain() */
            m_Backlog.append(data + off, len - off);
            break;
        }

        size_t used   = 0;
        Status status = this->parse(data + off, len - off, &used);

        off += used;

        /* A hook let go of the connection */
        if (m_Destroyed || m_Closing) {
            break;
        }

        if (status == kStatus_NeedMore || status == kStatus_Aborted) {
            break;
        }

        if (status == kStatus_Error) {
            uint16_t code = 400;

            switch (this->getError()) {
                case kError_HeadersTooLarge:
                    code = 431;
                    break;
                case kError_BodyTooLarge:
                    code = 413;
                    break;
                case kError_Refused:
                    code = m_RefuseCode ? m_RefuseCode : 400;
                    break;
                default:
                    break;
            }

            ndm_logf(NDM_LOG_ERROR, "HTTPServer", "Invalid request (%u) : %s",
                     code, this->getErrorReason());

            this->sendError(code);
            break;
        }

        if (this->getMethodId() == HTTP_CONNECT) {
            /*
                A tunnel, which this isn't. llhttp ends such a request at
                its headers whatever they say of a body : what follows
                can't be read as the next request, a proxy before us may
                have read it as the body of this one.
            */
            this->sendError(405);
            break;
        }

        if (status == kStatus_Upgrade) {
            const char *to = this->getHeader("upgrade");

            if (to && this->onUpgrade(to)) {
                m_Upgraded = true;
                continue;
            }

            /*
                Nothing here speaks this protocol : the request is answered
                as if it didn't ask (RFC 9110, 7.8), and HTTP goes on
            */
        }

        m_RequestsCount++;
        m_Handling = true;

        this->handleRequest();

        if (m_Handling) {
            /* Answered later : what the client sent after it waits */
            if (off < len && !m_Closing && !m_Destroyed) {
                m_Backlog.append(data + off, len - off);
            }
            break;
        }
    }

    m_Busy--;

    if (!m_Busy && m_Destroyed) {
        delete this;
    }
}

void HTTPClientConnection::handleRequest()
{
    HTTPResponse *response = this->onCreateResponse();

    m_Response      = response;
    response->m_Con = this;

    m_InHandler = true;

    bool handled = m_HTTPServer ? m_HTTPServer->onRequest(this) : false;

    m_InHandler = false;

    /* Ended in the handler, or the client is gone : it's not ours anymore */
    if (m_Destroyed || m_Response != response) {
        return;
    }

    if (!handled) {
        /* Nothing is going to answer */
        if (!response->isHeadersAlreadySent()) {
            response->setStatusCode(404);
        }

        response->end();

        return;
    }

    if (response->m_HeadPending && !response->isHeadersAlreadySent()) {
        /* writeHead() without anything after : a body that comes later */
        response->m_Writing = true;
        response->sendHeaders(HTTPResponse::kFraming_Chunked, 0);
        response->endWriting();
    }
}

/* A response made here, for a request that can't be given to the server */
void HTTPClientConnection::sendError(uint16_t code)
{
    char response[256];

    int len = snprintf(response, sizeof(response),
                       "HTTP/1.1 %u %s\r\n"
                       "Connection: close\r\n"
                       "Content-Length: 0\r\n\r\n",
                       code, HTTPResponse::StatusDescription(code));

    m_Closing = true;

    if (m_SocketClient) {
        APE_socket_write(m_SocketClient, response, len, APE_DATA_COPY);
    }

    this->shutdown();
}

void HTTPClientConnection::responseEnded(bool closing)
{
    m_Response = NULL;
    m_Handling = false;

    m_LastAcitivty = Utils::GetTick(true);

    if (m_Body) {
        m_Body->used = 0;
    }

    if (closing || m_HTTPServer == NULL) {
        m_Closing = true;
        m_Backlog.clear();

        this->shutdown();

        return;
    }

    /*
        The requests that waited : from the loop, not from under what ended
        the response (process() goes on by itself when it's what called)
    */
    if (!m_Busy && !m_Backlog.empty()) {
        this->scheduleBacklog();
    }
}

void HTTPClientConnection::onHTTPMessageBegin()
{
    m_RefuseCode = 0;

    if (m_Body) {
        m_Body->used = 0;
    }
}

HTTPParser::HeadersAction HTTPClientConnection::onHTTPHeaders()
{
    const char *expect = this->getHeader("expect");

    if (expect) {
        if (strcasecmp(expect, "100-continue") != 0) {
            m_RefuseCode = 417;

            return kHeaders_Refuse;
        }

        /* The client waits for this before it sends the body */
        if (m_SocketClient && this->getHTTPMajor() == 1
            && this->getHTTPMinor() >= 1
            && (this->getContentLength() > 0 || this->isChunked())) {

            APE_socket_write(
                m_SocketClient,
                const_cast<char *>("HTTP/1.1 100 Continue\r\n\r\n"),
                sizeof("HTTP/1.1 100 Continue\r\n\r\n") - 1, APE_DATA_STATIC);
        }
    }

    this->onHeaderEnded();

    return kHeaders_Continue;
}

bool HTTPClientConnection::onHTTPBody(const char *data, size_t len)
{
    if (len == 0) {
        return true;
    }

    if (m_Body == NULL) {
        m_Body = buffer_new(std::max<size_t>(len, 2048));
    }

    buffer_append_data(m_Body, reinterpret_cast<const unsigned char *>(data),
                       len);

    if (m_HTTPServer) {
        m_HTTPServer->onData(this, data, len);
    }

    return true;
}

void HTTPClientConnection::shutdown()
{
    if (m_SocketClient) {
        APE_socket_shutdown(m_SocketClient);
    }
}

void HTTPClientConnection::close()
{
    this->shutdown();
}

HTTPResponse *HTTPClientConnection::onCreateResponse()
{
    return new HTTPResponse();
}

void HTTPClientConnection::dettach()
{
    if (m_HTTPServer) {
        m_HTTPServer->m_ClientConnections.erase(this);
        m_HTTPServer = nullptr;
    }

    if (m_SocketClient) {
        m_SocketClient->ctx = NULL;
        m_Closing           = true;

        /* What a subclass has to say before it goes (a WebSocket) */
        this->close();

        m_SocketClient = NULL;
    }
}

/* The socket was closed. Deletes the connection */
void HTTPClientConnection::Disconnected(HTTPClientConnection *con,
                                        ape_global *ape)
{
    con->m_Closing = true;

    /*
        What is told below can run JS, which can stop the server : the
        connection is then destroyed by it, and must last until the end
        of this function.
    */
    con->m_Busy++;

    /* The socket is freed once this returns : nothing may use it anymore */
    if (con->m_SocketClient) {
        con->m_SocketClient->ctx = NULL;
        con->m_SocketClient      = NULL;
    }

    if (con->m_HTTPServer) {
        con->m_HTTPServer->onClientDisconnect(con);
    }

    con->onDisconnect(ape);

    if (con->m_Response) {
        /* The response is told : nobody is there to get it */
        HTTPResponse *response = con->m_Response;

        con->m_Response = NULL;
        response->detach(true);
    }

    con->m_Busy--;
    con->destroy();
}

void HTTPClientConnection::destroy()
{
    if (m_Busy) {
        /* When process() returns. What can be done now is */
        if (!m_Destroyed) {
            m_Destroyed = true;
            this->teardown();
        }

        return;
    }

    delete this;
}

void HTTPClientConnection::teardown()
{
    ape_global *ape = Binding::NidiumJS::GetNet();

    m_Closing = true;

    if (m_TimeoutTimer) {
        APE_timer_clearbyid(ape, m_TimeoutTimer, 1);
        m_TimeoutTimer = 0;
    }

    if (m_BacklogTimer) {
        APE_timer_clearbyid(ape, m_BacklogTimer, 1);
        m_BacklogTimer = 0;
    }

    if (m_Response) {
        HTTPResponse *response = m_Response;

        m_Response = NULL;
        response->detach(false);
    }

    if (m_HTTPServer) {
        m_HTTPServer->m_ClientConnections.erase(this);
        m_HTTPServer = nullptr;
    }

    if (m_SocketClient) {
        m_SocketClient->ctx = NULL;
        this->shutdown();

        m_SocketClient = NULL;
    }
}

HTTPClientConnection::~HTTPClientConnection()
{
    this->teardown();

    if (m_Body) {
        buffer_destroy(m_Body);
    }
};

// }}}

// {{{ HTTPResponse

HTTPResponse::HTTPResponse(uint16_t code) : m_Statuscode(code)
{
    this->setHeader("Server", "nidium/" NIDIUM_VERSION_STR);
}

HTTPResponse::~HTTPResponse()
{
    /* Deleted by its owner while the connection has it (the end of the JS engine) */
    if (m_Con && m_Con->m_Response == this) {
        m_Con->m_Response = NULL;
    }
}

bool HTTPResponse::setHeader(const char *key, const char *val)
{
    if (m_HeaderSent || !HTTPHeaders::IsValidName(key, strlen(key))
        || !HTTPHeaders::IsValidValue(val, strlen(val))) {
        return false;
    }

    this->removeHeader(key);

    m_Headers.emplace_back(HeaderName(key), val);

    return true;
}

bool HTTPResponse::addHeader(const char *key, const char *val)
{
    if (m_HeaderSent || !HTTPHeaders::IsValidName(key, strlen(key))
        || !HTTPHeaders::IsValidValue(val, strlen(val))) {
        return false;
    }

    m_Headers.emplace_back(HeaderName(key), val);

    return true;
}

void HTTPResponse::removeHeader(const char *key)
{
    for (auto it = m_Headers.begin(); it != m_Headers.end();) {
        if (strcasecmp(it->first.c_str(), key) == 0) {
            it = m_Headers.erase(it);
        } else {
            ++it;
        }
    }
}

const char *HTTPResponse::getHeader(const char *key) const
{
    for (const auto &header : m_Headers) {
        if (strcasecmp(header.first.c_str(), key) == 0) {
            return header.second.c_str();
        }
    }

    return NULL;
}

const char *HTTPResponse::StatusDescription(uint16_t code)
{
    for (int i = 0; HTTPCodes[i].desc != NULL; i++) {
        if (HTTPCodes[i].code == code) {
            return HTTPCodes[i].desc;
        }
    }

    return "Unknown";
}

const char *HTTPResponse::getStatusDesc() const
{
    return StatusDescription(m_Statuscode);
}

/*
    The status line and the headers. |framing| is what the caller knows of
    the body (its |length|, or that it comes in parts) : the request and
    the headers that were set say the rest.
*/
bool HTTPResponse::sendHeaders(Framing framing, size_t length)
{
    HTTPClientConnection *con = m_Con;

    if (con == NULL || con->getSocket() == NULL || m_HeaderSent) {
        return false;
    }

    bool head   = con->getMethodId() == HTTP_HEAD;
    bool http10 = con->getHTTPMajor() < 1
                  || (con->getHTTPMajor() == 1 && con->getHTTPMinor() == 0);
    bool bodyless = m_Statuscode == 204 || m_Statuscode == 304
                    || (m_Statuscode >= 100 && m_Statuscode < 200);

    /* How the body ends is decided here */
    this->removeHeader("Transfer-Encoding");

    /* Digits only : strtoull() alone takes a sign and spaces */
    const char *declared = this->getHeader("Content-Length");
    uint64_t declaredLen = 0;

    if (declared) {
        size_t digits = strspn(declared, "0123456789");

        if (digits == 0 || digits > 18 || declared[digits] != '\0') {
            this->removeHeader("Content-Length");
            declared = NULL;
        } else {
            declaredLen = strtoull(declared, NULL, 10);
        }
    }

    if (bodyless) {
        framing = kFraming_None;

        if (m_Statuscode != 304) {
            this->removeHeader("Content-Length");
        }
    } else if (declared) {
        /* The application says how long the body is : it's sent as it is */
        framing    = kFraming_Length;
        m_Declared = declaredLen;
    } else if (framing == kFraming_Chunked) {
        if (http10) {
            /* No chunks before HTTP/1.1 : the body ends with the connection */
            framing = kFraming_Close;
        } else {
            m_Headers.emplace_back("Transfer-Encoding", "chunked");
        }
    } else if (!head || length) {
        m_Declared = length;
        m_Headers.emplace_back("Content-Length", std::to_string(length));
    }

    const char *connection = this->getHeader("Connection");

    m_Close = !con->shouldKeepAlive() || framing == kFraming_Close
              || con->getHTTPServer() == NULL
              || (con->m_MaxRequestsCount
                  && con->m_RequestsCount >= con->m_MaxRequestsCount)
              || (connection && HasToken(connection, "close"));

    if (connection == NULL) {
        if (m_Close) {
            m_Headers.emplace_back("Connection", "close");
        } else if (http10) {
            m_Headers.emplace_back("Connection", "keep-alive");
        }
    }

    if (this->getHeader("Date") == NULL) {
        char httpdate[256];
        Utils::HTTPTime(httpdate);

        m_Headers.emplace_back("Date", httpdate);
    }

    std::string out = "HTTP/1.1 " + std::to_string(m_Statuscode) + " "
                      + this->getStatusDesc() + "\r\n";

    for (const auto &header : m_Headers) {
        out += header.first;
        out += ": ";
        out += header.second;
        out += "\r\n";
    }

    out += "\r\n";

    /* The headers of a response to HEAD are the ones GET would get */
    m_Framing    = head ? kFraming_None : framing;
    m_HeaderSent = true;

    APE_socket_write(con->getSocket(), const_cast<char *>(out.data()),
                     out.size(), APE_DATA_COPY);

    return true;
}

void HTTPResponse::writeBody(const char *buf, size_t len)
{
    if (m_Con == NULL || m_Con->getSocket() == NULL || len == 0) {
        return;
    }

    ape_socket *socket = m_Con->getSocket();

    switch (m_Framing) {
        case kFraming_None:
            break;
        case kFraming_Chunked: {
            char size[32];
            int sizelen = snprintf(size, sizeof(size), "%zx\r\n", len);

            APE_socket_write(socket, size, sizelen, APE_DATA_COPY);
            APE_socket_write(socket, const_cast<char *>(buf), len,
                             APE_DATA_COPY);
            APE_socket_write(socket, const_cast<char *>("\r\n"), 2,
                             APE_DATA_STATIC);
            break;
        }
        case kFraming_Length:
            /*
                Never more than what was announced : the client would read
                the rest as the start of the next response
            */
            if (len > m_Declared - m_Written) {
                len     = m_Declared - m_Written;
                m_Close = true;
            }

            if (len) {
                APE_socket_write(socket, const_cast<char *>(buf), len,
                                 APE_DATA_COPY);
            }
            break;
        case kFraming_Close:
            APE_socket_write(socket, const_cast<char *>(buf), len,
                             APE_DATA_COPY);
            break;
    }

    m_Written += len;
}

/*
    A write can find out that the client is gone, which lets go of the
    response (detach()) : it's then released here, once nothing uses it
*/
bool HTTPResponse::endWriting()
{
    m_Writing = false;

    if (m_ReleasePending) {
        m_ReleasePending = false;
        this->onRelease();

        return false;
    }

    return true;
}

bool HTTPResponse::writeHead()
{
    if (!this->isWritable() || m_HeaderSent || m_Writing) {
        return false;
    }

    if (m_Con->inHandler()) {
        /* With what is written next, or when the handler returns */
        m_HeadPending = true;

        return true;
    }

    m_Writing = true;

    this->sendHeaders(kFraming_Chunked, 0);

    return this->endWriting();
}

bool HTTPResponse::write(const char *buf, size_t len)
{
    if (!this->isWritable() || m_Writing || m_Con->getSocket() == NULL) {
        return false;
    }

    ape_socket *socket = m_Con->getSocket();

    m_Writing = true;

    APE_socket_cork(socket);

    if (!m_HeaderSent) {
        this->sendHeaders(kFraming_Chunked, 0);
    }

    this->writeBody(buf, len);

    /* Freed later if the write closed it : still a socket here */
    APE_socket_uncork(socket);

    return this->endWriting();
}

bool HTTPResponse::end(const char *buf, size_t len)
{
    if (!this->isWritable() || m_Writing || m_Con->getSocket() == NULL) {
        return false;
    }

    ape_socket *socket = m_Con->getSocket();

    m_Writing = true;

    APE_socket_cork(socket);

    if (!m_HeaderSent) {
        this->sendHeaders(kFraming_Length, len);
    }

    this->writeBody(buf, len);

    if (m_Framing == kFraming_Chunked && m_Con && m_Con->getSocket()) {
        APE_socket_write(socket, const_cast<char *>("0\r\n\r\n"), 5,
                         APE_DATA_STATIC);
    }

    /*
        Not the body that was announced : the client can only be told by
        the end of the connection
    */
    if (m_Framing == kFraming_Length && m_Written != m_Declared) {
        m_Close = true;
    }

    APE_socket_uncork(socket);

    if (!this->endWriting()) {
        return false;
    }

    if (m_Con == NULL) {
        return false;
    }

    this->finish();

    return true;
}

size_t HTTPResponse::getBufferedAmount() const
{
    ape_socket *socket = this->isWritable() ? m_Con->getSocket() : NULL;

    return socket ? socket->current_buffer_memory_bytes : 0;
}

/* Can delete the response */
void HTTPResponse::finish()
{
    HTTPClientConnection *con = m_Con;

    m_Ended = true;
    m_Con   = NULL;

    con->responseEnded(m_Close);

    this->onRelease();
}

/* Can delete the response */
void HTTPResponse::detach(bool notify)
{
    m_Con = NULL;

    if (notify && !m_Ended) {
        this->onClose();
    }

    if (m_Writing) {
        m_ReleasePending = true;

        return;
    }

    this->onRelease();
}

// }}}

} // namespace Net
} // namespace Nidium
