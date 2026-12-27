/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef net_httpserver_h__
#define net_httpserver_h__

#include <stdio.h>

#include <string>
#include <vector>
#include <utility>
#include <unordered_map>

#include <ape_netlib.h>

#include "Core/Messages.h"
#include "Core/Events.h"
#include "Net/HTTPParser.h"

namespace Nidium {
namespace Net {

class HTTPClientConnection;
class HTTPResponse;

// {{{ HTTPServer
class HTTPServer : public Nidium::Core::Events
{
public:
    static const uint8_t EventID = 3;

    enum Events { kEvents_None = 1 };

    /* How big the body of a request can be, unless setMaxBodySize() says */
    static const uint64_t kDefaultMaxBodySize = 64ULL * 1024 * 1024;
    /* How long a client can stay silent while it's waited for (ms) */
    static const int kDefaultClientTimeout = 10000;

    HTTPServer(uint16_t port, const char *ip = "0.0.0.0", bool secure = false);
    virtual ~HTTPServer();

    /*
        @param reuseport true to allow the server to re use the listening port
        @param timeout <seconds> to set a TCP keepalive timeout
    */
    bool start(bool reuseport = false, int timeout = 0);
    /* Stop listening, and close every connection */
    void stop();

    bool isListening() const
    {
        return m_Listening;
    }

    ape_socket *getSocket() const
    {
        return m_Socket;
    }

    /*
        Subclasses can override this in order to set
        their own HTTPClientConnection subclass.

        HTTPClientConnection is then automatically
        deleted when the socket disconnect.

    */
    virtual HTTPClientConnection *onClientConnect(ape_socket *client,
                                                  ape_global *ape);

    /*
        Callbacks for subclasses
    */
    virtual void onClientConnect(HTTPClientConnection *client) {};
    virtual void onClientDisconnect(HTTPClientConnection *client) {};
    /* A part of the body of a request came */
    virtual void onData(HTTPClientConnection *client,
                        const char *buf,
                        size_t len) {};

    /*
        A request is complete : its response (client->getResponse()) is to
        be ended, now or later. Nothing else is read from the client until
        then. false when nothing is going to answer : the client gets a 404.
    */
    virtual bool onRequest(HTTPClientConnection *client)
    {
        return false;
    };

    uint16_t getPort() const
    {
        return m_Port;
    }

    const char *getIP() const
    {
        return m_IP;
    }

    /* For the connections to come */
    void setMaxBodySize(uint64_t size)
    {
        m_MaxBodySize = size;
    }

    uint64_t getMaxBodySize() const
    {
        return m_MaxBodySize;
    }

    /* Milliseconds, 0 for no limit */
    void setClientTimeout(int ms)
    {
        m_ClientTimeout = ms;
    }

    int getClientTimeout() const
    {
        return m_ClientTimeout;
    }

    void shutdownClients();


    std::unordered_map<HTTPClientConnection *, HTTPClientConnection *>
        m_ClientConnections;

private:
    ape_socket *m_Socket;
    char *m_IP;
    uint16_t m_Port;
    bool m_Listening = false;

    uint64_t m_MaxBodySize = kDefaultMaxBodySize;
    int m_ClientTimeout    = kDefaultClientTimeout;
};
// }}}

//  {{{ HTTPResponse
/*
    The response to one request. It's made by the connection when the
    request is complete, and is the one of the connection until it's ended
    or the client is gone : after that, whatever is written returns false
    and does nothing.

    The headers are sent with the first thing that is written. A response
    that is ended at once (end() without write() before) has the length of
    its body ; one that is written in parts is chunked, unless a
    Content-Length header was set.

    TODO: add APE_socket_sendfile() support
*/
class HTTPResponse
{
public:
    friend HTTPClientConnection;

    typedef std::vector<std::pair<std::string, std::string>> Headers;

    virtual ~HTTPResponse();

    /*
        false when the name or the value can't be a header, or when the
        headers are already sent. Replaces the headers of this name.
    */
    bool setHeader(const char *key, const char *val);
    /* Another header of this name (Set-Cookie) */
    bool addHeader(const char *key, const char *val);
    void removeHeader(const char *key);
    /* NULL when it isn't set. The name in any case */
    const char *getHeader(const char *key) const;

    const Headers &getHeaders() const
    {
        return m_Headers;
    }

    void setStatusCode(uint16_t code)
    {
        if (!m_HeaderSent) {
            m_Statuscode = code;
        }
    }

    uint16_t getStatusCode() const
    {
        return m_Statuscode;
    }

    const char *getStatusDesc() const;
    static const char *StatusDescription(uint16_t code);

    /*
        Send the headers, for a body written in parts. In the handler of
        the request they only go once it returned, or with what is written
        before : a response that is ended there is one message.
    */
    bool writeHead();

    /*
        A part of the body. What the system doesn't take at once is copied,
        without any limit : a long body has to look at getBufferedAmount(),
        and to wait for onDrain() when it isn't 0
    */
    bool write(const char *buf, size_t len);

    /*
        What was written that the system didn't take yet, because the client
        reads slower than it's written to. 0 once nothing can be written.
    */
    size_t getBufferedAmount() const;

    /* The last part of the body, if any, and the end of the response */
    bool end(const char *buf = NULL, size_t len = 0);

    bool isHeadersAlreadySent() const
    {
        return m_HeaderSent;
    }

    bool isEnded() const
    {
        return m_Ended;
    }

    /* The client is there, and the response isn't ended */
    bool isWritable() const
    {
        return m_Con != NULL && !m_Ended;
    }

protected:
    explicit HTTPResponse(uint16_t code = 200);

    /*
        The client is gone before the response was ended. Not called when
        the connection is destroyed with its server.
    */
    virtual void onClose() {};

    /*
        getBufferedAmount() is 0 again. Not called for what was sent at once.
        The response can be ended from there.
    */
    virtual void onDrain() {};

    /*
        The connection is done with the response : ended, or the client is
        gone. Nothing uses it after this, which deletes it unless a subclass
        has another owner for it.
    */
    virtual void onRelease()
    {
        delete this;
    }

private:
    enum Framing {
        /* The body has the length the headers say */
        kFraming_Length,
        kFraming_Chunked,
        /* The body ends with the connection (HTTP/1.0) */
        kFraming_Close,
        /* The response has no body (HEAD, 204, 304) */
        kFraming_None
    };

    bool sendHeaders(Framing framing, size_t length);
    void writeBody(const char *buf, size_t len);
    /* false when the client went away while it was written to */
    bool endWriting();
    void finish();
    /* The connection lets go of the response */
    void detach(bool notify);

    Headers m_Headers;
    uint16_t m_Statuscode;
    bool m_HeaderSent = false;
    bool m_Ended      = false;
    /* writeHead() was called in the handler : the headers go when it returns */
    bool m_HeadPending = false;
    /* The connection is closed once the response is sent */
    bool m_Close      = false;
    Framing m_Framing = kFraming_Length;
    /* What the headers say the body is long of, and what was written of it */
    uint64_t m_Declared = 0;
    uint64_t m_Written  = 0;
    /* In write() or end() : the response isn't released under them */
    bool m_Writing        = false;
    bool m_ReleasePending = false;

    HTTPClientConnection *m_Con = NULL;
};
// }}}

// {{{ HTTPClientConnection
/*
    A client of the server : its socket, and the request it's sending. One
    request is handled at a time : what the client sends while a response
    isn't ended waits (kMaxBacklog at most).

    It's deleted when its socket is closed, or with its server.
*/
class HTTPClientConnection : public HTTPParser
{
public:
    friend HTTPResponse;
    friend HTTPServer;

    /* What a client can send ahead of the response it waits for */
    static const size_t kMaxBacklog = 1024 * 1024;
    /*
        A client that has more than this to read gets no other request
        handled until all of it is sent (onDrain())
    */
    static const size_t kMaxPendingOutput = 1024 * 1024;

    HTTPClientConnection(HTTPServer *httpserver, ape_socket *socket);
    virtual ~HTTPClientConnection();

    ape_socket *getSocket() const
    {
        return m_SocketClient;
    }

    HTTPServer *getHTTPServer() const
    {
        return m_HTTPServer;
    }

    /* The body of the request, NULL when it has none */
    buffer *getBody() const
    {
        return m_Body;
    }

    void onRead(const char *data, size_t len, ape_global *ape);
    /* Nothing waits to be sent anymore, after something had to */
    void onDrain();

    void setContext(void *arg)
    {
        m_Ctx = arg;
    }
    void *getContext() const
    {
        return m_Ctx;
    }

    /* The response to the request being handled, NULL otherwise */
    HTTPResponse *getResponse()
    {
        return m_Response;
    }

    /* Milliseconds without anything from the client, 0 for no limit */
    void setTimeout(int val);

    uint64_t getTimeoutAfterMs() const
    {
        return m_ClientTimeoutMs;
    }

    uint64_t getLastActivity() const
    {
        return m_LastAcitivty;
    }

    void setMaxRequestsCount(uint64_t n)
    {
        m_MaxRequestsCount = n;
    }

    /* A request is being handled : its response isn't ended */
    bool isHandling() const
    {
        return m_Handling;
    }

    /* In HTTPServer::onRequest() */
    bool inHandler() const
    {
        return m_InHandler;
    }

    /* Leave the server : nothing is told to it anymore, the socket is closed */
    void dettach();

    /*
        Delete the connection : now, or when what is using it returns (it
        can be asked from the handler of a request)
    */
    void destroy();

    /* The socket of |con| was closed : deletes it */
    static void Disconnected(HTTPClientConnection *con, ape_global *ape);

    virtual HTTPResponse *onCreateResponse();

    virtual void onHeaderEnded() {};
    virtual void onDisconnect(ape_global *ape) {};
    /*
        The client asks for another protocol. true when the connection
        switches to it : what comes next is given to onContent(). false to
        answer the request as any other.
    */
    virtual bool onUpgrade(const char *to)
    {
        return false;
    };
    virtual void onContent(const char *data, size_t len) {};

    /* Close the connection once what was written is sent */
    virtual void close();

    void *m_Ctx;

protected:
    void onHTTPMessageBegin() override;
    HeadersAction onHTTPHeaders() override;
    bool onHTTPBody(const char *data, size_t len) override;

    ape_socket *m_SocketClient;
    HTTPServer *m_HTTPServer;
    HTTPResponse *m_Response;
    uint64_t m_TimeoutTimer;
    uint64_t m_LastAcitivty;
    int m_ClientTimeoutMs;
    uint64_t m_RequestsCount;
    uint64_t m_MaxRequestsCount;

private:
    static int CheckTimeout(void *arg);
    static int ReadBacklog(void *arg);
    void scheduleBacklog();
    /* The client has a lot to read of what it was sent already */
    bool outputBlocked() const;

    void process(const char *data, size_t len);
    /* What the destructor does that can be done before it */
    void teardown();
    void handleRequest();
    void sendError(uint16_t code);
    /* The response to the request was ended */
    void responseEnded(bool closing);
    void shutdown();

    buffer *m_Body = NULL;
    /* What the client sent after the request being handled */
    std::string m_Backlog;
    uint64_t m_BacklogTimer = 0;
    /* The status of the response to a request that was refused */
    uint16_t m_RefuseCode = 0;

    bool m_Handling  = false;
    bool m_InHandler = false;
    bool m_Upgraded  = false;
    /* Nothing more is read : the connection is being closed */
    bool m_Closing = false;
    /* In process() */
    int m_Busy       = 0;
    bool m_Destroyed = false;
};
// }}}

} // namespace Net
} // namespace Nidium

#endif
