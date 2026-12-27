/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef net_http_h__
#define net_http_h__

#include <memory>
#include <string>
#include <vector>
#include <utility>

#include <ape_netlib.h>

#define HTTP_MAX_CL (1024ULL * 1024ULL * 1024ULL * 2ULL)
#define HTTP_DEFAULT_TIMEOUT 15000

#include "Core/Messages.h"
#include "Core/Port.h"
#include "Net/HTTPDecoder.h"
#include "Net/HTTPParser.h"

namespace Nidium {
namespace Net {

// {{{ HTTPURL
/*
    What a client connects to and asks for, read from a URL by the parser
    of the URL class (ada)
*/
struct HTTPURL
{
    /* "http" (and https) or "ws" (and wss) */
    enum Family { kFamily_HTTP, kFamily_WebSocket };

    /* A name or an address, without the brackets of an IPv6 one */
    std::string host;
    /* The path and the query, as they are sent : "/" at least */
    std::string path;
    /* The whole URL, normalized, without credentials nor fragment */
    std::string href;
    /* Decoded */
    std::string username;
    std::string password;
    uint16_t port = 0;
    bool secure   = false;

    /*
        A URL without scheme is one of the family ("example.com:8080/path"
        is http://example.com:8080/path). false when the URL isn't valid,
        or has another scheme.
    */
    static bool Parse(const char *url, Family family, HTTPURL *out);

    /* |reference| (a path, a whole URL...) read from this URL */
    bool resolve(const char *reference, Family family, HTTPURL *out) const;

    bool sameOrigin(const HTTPURL &other) const
    {
        return secure == other.secure && port == other.port
               && host == other.host;
    }

    bool isDefaultPort() const
    {
        return port == (secure ? 443 : 80);
    }

    /* What the Host header is */
    std::string authority() const;
};
// }}}

// {{{ HTTPRequest

class HTTPRequest
{
public:
    enum HTTPMethod {
        kHTTPMethod_Get,
        kHTTPMethod_Post,
        kHTTPMethod_Head,
        kHTTPMethod_Put,
        kHTTPMethod_Delete,
        kHTTPMethod_Patch,
        kHTTPMethod_Options
    } m_Method;

    typedef std::vector<std::pair<std::string, std::string>> Headers;

    explicit HTTPRequest(const char *url);
    ~HTTPRequest();

    /* false when |name| isn't a method that can be sent */
    static bool MethodFromName(const char *name, HTTPMethod *method);
    static const char *MethodName(HTTPMethod method);

    /* Back to a GET without body, with the default headers. The URL is kept */
    void recycle();

    /*
        false when the name or the value can't be a header (a line feed in
        it would start another header). Replaces the header of this name.
    */
    bool setHeader(const char *key, const char *val);
    void removeHeader(const char *key);
    /* NULL when it isn't set. The name in any case */
    const char *getHeader(const char *key) const;

    const Headers &getHeaders() const
    {
        return m_Headers;
    }

    /* The request line and the headers, as they are sent */
    buffer *getHeadersData() const;

    bool isValid() const
    {
        return m_Valid;
    }

    const char *getHost() const
    {
        return m_URL.host.c_str();
    }

    const char *getPath() const
    {
        return m_URL.path.c_str();
    }

    u_short getPort() const
    {
        return m_URL.port;
    }

    bool isSSL() const
    {
        return m_URL.secure;
    }

    const HTTPURL &getURL() const
    {
        return m_URL;
    }

    /*
        Another path (and query) on the same server, read from the current
        URL : "/items?page=2", "../other". false when it isn't one.
    */
    bool setPath(const char *path);

    /* The body. It belongs to the request, which frees it with the releaser */
    void setData(char *data, size_t len);
    void clearData();

    const char *getData() const
    {
        return m_Data;
    }

    size_t getDataLength() const
    {
        return m_DataLen;
    }

    void setDataReleaser(void (*datafree)(void *))
    {
        m_Datafree = datafree;
    }

    /* The method sends the body */
    bool hasBody() const
    {
        return m_Data != NULL && m_Method != kHTTPMethod_Get
               && m_Method != kHTTPMethod_Head;
    }

    /*
        Refuse the servers without a valid certificate (https). Enabled by default
    */
    void setVerifyCertificate(bool verify)
    {
        m_VerifyCertificate = verify;
    }

    bool verifyCertificate() const
    {
        return m_VerifyCertificate;
    }

    bool resetURL(const char *url);

    /*
        Update the request according to the "Location" header of a response
        with this status. false when the location can't be requested.
    */
    bool redirect(const char *location, int status = 302);

private:
    void setDefaultHeaders();

    HTTPURL m_URL;
    bool m_Valid = false;

    char *m_Data;
    size_t m_DataLen;
    void (*m_Datafree)(void *);

    Headers m_Headers;

    bool m_VerifyCertificate = true;
};
// }}}

// {{{ HTTP
class HTTPDelegate;

/*
    An HTTP/1.1 client : one connection, kept open between two requests to
    the same server, and one request at a time.

    The delegate is called while a response is read (onHeader(),
    onProgress()) and when the request ends (onRequest(), or onError()).
    From onHeader() and onProgress() it can stop the request but not start
    another one ; in onRequest() and onError() the request is over, and
    another one can be started. None of them may delete the HTTP object.
*/
class HTTP
    : public Nidium::Core::Messages
    , public HTTPParser
{
private:
    void *m_Ptr;

public:
    enum DataType {
        DATA_STRING = 1,
        DATA_BINARY,
        DATA_IMAGE,
        DATA_AUDIO,
        DATA_JSON,
        DATA_NULL,
        DATA_END
    } nidium_http_data_type;

    /*
        Why the certificate has been refused, after an ERROR_CERTIFICATE
    */
    const std::string &getCertificateError() const
    {
        return m_CertificateError;
    }

    enum HTTPError {
        ERROR_NOERR,
        ERROR_TIMEOUT,
        ERROR_RESPONSE,
        ERROR_DISCONNECTED,
        ERROR_SOCKET,
        ERROR_HTTPCODE,
        ERROR_REDIRECTMAX,
        ERROR_CERTIFICATE,
        _ERROR_END_
    };

    const static char *HTTPErrorDescription[];

    ape_global *m_Net;
    ape_socket *m_CurrentSock;

    /*
        How long the server can stay silent while it's waited for, in
        milliseconds. 0 for no limit.
    */
    uint32_t m_Timeout;

    HTTPDelegate *m_Delegate;

    struct HTTPData
    {
        /* The body received so far : resetData() empties it */
        buffer *m_Data;
        /* 0 when the response doesn't tell, or tells the size of what is compressed */
        uint64_t m_ContentLength;
        uint16_t m_StatusCode;
    } m_HTTP;

    void stopRequest(bool timeout = false);
    void setPrivate(void *ptr);
    void *getPrivate();

    void resetData()
    {
        if (m_HTTP.m_Data == NULL) {
            return;
        }
        m_HTTP.m_Data->used = 0;
    }

    /*
        The most the delegate can get of a compressed body, whose size isn't
        known. UINT64_MAX when there is no telling
    */
    uint64_t getMaxDecodedLength() const
    {
        return m_Decoder && this->hasContentLength()
                   ? m_Decoder->maxSize(this->getContentLength())
                   : UINT64_MAX;
    }

    uint64_t getFileSize() const
    {
        return m_FileSize;
    }

    /* The status of the last response, until another request is made */
    uint16_t getStatusCode() const
    {
        return m_HTTP.m_StatusCode;
    }

    /* The Content-Type of the response being received, without its parameters */
    const std::string &getContentType() const
    {
        return m_ContentType;
    }

    /* Its "charset" parameter, in lower case : empty when it has none */
    const std::string &getCharset() const
    {
        return m_Charset;
    }

    HTTPRequest *getRequest() const
    {
        return m_Request;
    }

    void setTimeout(uint32_t ms)
    {
        m_Timeout = ms;
    }

    /* Close the connection, also one that is kept for the next request */
    void close(bool now = false)
    {
        this->dropConnection(now);
    }

    /*
        Send |req|, which then belongs to this object (the same request can
        be given again). false when it couldn't be started : a request is
        in progress, or no connection can be made. The delegate is then
        not called.
    */
    bool request(HTTPRequest *req,
                 HTTPDelegate *delegate,
                 bool forceNewConnection = false);

    bool canDoRequest() const
    {
        return !m_Requesting;
    }

    /*
        For a delegate that can't take more of the body for now, once the
        headers came (from onHeader(), onProgress() or anywhere else) : it
        isn't told of the rest of the response, nor of its end or of an
        error, until resume(). The server is made to wait (nothing is read
        from the socket), and its silence isn't counted.
    */
    void pause();
    /* The delegate is told of what waits from the loop, never from this call */
    void resume();

    bool isPaused() const
    {
        return m_Paused;
    }

    /*
        The most a body can be. For the delegates that keep it whole (the
        default is HTTP_MAX_CL) : one that empties the buffer as it reads
        can have UINT64_MAX
    */
    void setMaxBody(uint64_t max)
    {
        m_MaxBody = max;
    }

    void setMaxRedirect(int max)
    {
        m_MaxRedirect = max;
    }

    void setFollowLocation(bool toggle)
    {
        m_FollowLocation = toggle;
    }

    /* The URL of the request (the last one, after a redirection) */
    const char *getPath() const
    {
        return m_Path.c_str();
    }

    /* How many redirections the request followed */
    int getRedirectCount() const
    {
        return m_Redirect.count;
    }

    HTTP(ape_global *n);
    ~HTTP();

protected:
    void onHTTPMessageBegin() override;
    HeadersAction onHTTPHeaders() override;
    bool onHTTPBody(const char *data, size_t len) override;

private:
    static void OnConnected(ape_socket *s, ape_global *ape, void *arg);
    static void OnDisconnect(ape_socket *s, ape_global *ape, void *arg);
    static void OnRead(ape_socket *s,
                       const uint8_t *data,
                       size_t len,
                       ape_global *ape,
                       void *arg);
    static int OnTimeout(void *arg);
    static int OnResume(void *arg);

    bool startRequest(bool forceNewConnection);
    bool createConnection();
    void sendRequest();
    void dropConnection(bool now);
    void read(const char *data, size_t len);
    void disconnected(const char *certificateError, bool broken);
    void responseEnded(bool connectionEnded);
    void fail(HTTPError err);
    void armTimeout();
    void clearTimeout();
    void clearResponse();
    void readContentType();
    /* Decodes the body if it's compressed, until its end or until pause() */
    bool readBody(const char *data, size_t len);
    bool deliverBody(const char *data, size_t len);
    void readHeld();
    bool holdEnd(bool connectionEnded, HTTPError error);
    void clearHeld();

    uint64_t m_FileSize;
    HTTPRequest *m_Request;
    std::string m_CertificateError;

    /* Between request() and the last call of the delegate */
    bool m_Requesting = false;
    /* The socket is connected (and its TLS session set up) */
    bool m_Connected = false;
    /* What the socket is connected to */
    HTTPURL m_Peer;
    /* The request was sent on a connection that served another one before */
    bool m_Reused = false;
    /* It was sent again on a new connection, the server having closed that one */
    bool m_Retried = false;
    /* Something of the response was received */
    bool m_ResponseBegan = false;
    /* The message being read is an interim response (1xx) : another follows */
    bool m_Interim = false;
    /* Why onHTTPHeaders() or onHTTPBody() refused the response */
    HTTPError m_PendingError = ERROR_NOERR;

    uint64_t m_TimeoutTimer = 0;
    uint64_t m_LastActivity = 0;

    /* Changes each time a request is started or ended */
    uint64_t m_Generation = 0;

    int m_MaxRedirect;
    bool m_FollowLocation;

    uint64_t m_MaxBody = HTTP_MAX_CL;

    bool m_Paused = false;
    /* What was read of the response when it was paused, for resume() */
    struct
    {
        /* As it came : a few bytes can be a lot once decoded */
        std::string data;
        /* There is some, or there can be more in the decoder alone */
        bool body = false;
        /* The response is complete, see responseEnded(), or can't be : fail() */
        bool end             = false;
        HTTPError error      = ERROR_NOERR;
        bool connectionEnded = false;
        uint64_t timer       = 0;
    } m_Held;

    /* When the body of the response is compressed */
    std::unique_ptr<HTTPDecoder> m_Decoder;

    std::string m_Path;
    std::string m_ContentType;
    std::string m_Charset;

    struct
    {
        std::string to;
        bool enabled;
        int count;
    } m_Redirect;
};
// }}}

// {{{ HTTPDelegate
class HTTPDelegate
{
public:
    virtual ~HTTPDelegate()
    {
    }

    /* The response is complete. Its headers : HTTP::headers() */
    virtual void onRequest(HTTP::HTTPData *h, HTTP::DataType) = 0;
    /* |len| bytes of the body were added to h->m_Data, at |offset| */
    virtual void onProgress(size_t offset,
                            size_t len,
                            HTTP::HTTPData *h,
                            HTTP::DataType)
        = 0;
    /* What was received of the body is still in HTTP::m_HTTP.m_Data */
    virtual void onError(HTTP::HTTPError err) = 0;
    /* The status and the headers of the response are known */
    virtual void onHeader() = 0;
    HTTP *m_HTTPRef;
};
// }}}

} /* namespace Core */
} /* namespace Nidium */

#endif
