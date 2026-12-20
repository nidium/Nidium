/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef net_httpparser_h__
#define net_httpparser_h__

#include <stdint.h>
#include <stddef.h>

#include <string>
#include <vector>

#include <llhttp.h>

namespace Nidium {
namespace Net {

// {{{ HTTPHeaders
/*
    The headers of a message, in the order they came, their names in lower
    case. Fields of the same name are one, their values joined with ", "
    (RFC 9110, 5.3). The trailers of a chunked body aren't there.
*/
class HTTPHeaders
{
public:
    struct Field
    {
        std::string name;
        std::string value;
    };

    /* NULL when the message doesn't have it. The name in any case */
    const char *get(const char *name) const;

    const std::vector<Field> &fields() const
    {
        return m_Fields;
    }

    bool empty() const
    {
        return m_Fields.empty();
    }

    void add(std::string &&name, std::string &&value);
    void clear();

    /*
        What a name and a value of a message that is written must be made
        of: a name is a token, a value has no control character (a line
        feed in one would start another header, or another message)
    */
    static bool IsValidName(const char *name, size_t len);
    static bool IsValidValue(const char *value, size_t len);

private:
    std::vector<Field> m_Fields;
};
// }}}

// {{{ HTTPParser
/*
    The messages of an HTTP/1 connection, read with llhttp. This is the only
    code that calls it : the client (HTTP), the connections of the server
    (HTTPClientConnection) and the handshake of a WebSocket use this class.

    parse() is given what the connection received and stops at the end of
    each message : what a complete message leads to (a response to write,
    another request, the connection closed) is done by the caller once
    parse() returned, never from inside llhttp. What is called while it
    parses is onHTTPHeaders() and onHTTPBody() : these can call reset(),
    which then takes effect once llhttp returned, but must neither call
    parse() nor delete the parser.
*/
class HTTPParser
{
public:
    enum Type { kType_Request, kType_Response };

    enum Status {
        /* Everything was read, the message isn't complete */
        kStatus_NeedMore,
        /* A message is complete, the next one starts after |used| bytes */
        kStatus_Message,
        /*
            Same, and the message asks for another protocol (or switches to
            it, for a response) : what follows isn't HTTP, unless the
            upgrade is declined, which is to call parse() again
        */
        kStatus_Upgrade,
        /* Not HTTP, or over a limit : see getError() */
        kStatus_Error,
        /* reset() was called while parsing : the rest was dropped */
        kStatus_Aborted
    };

    enum Error {
        kError_None,
        /* What was received isn't HTTP */
        kError_Syntax,
        /* The start line and the headers are over getMaxHeadersSize() */
        kError_HeadersTooLarge,
        /* The body is over getMaxBodySize() */
        kError_BodyTooLarge,
        /* onHTTPHeaders() or onHTTPBody() refused the message */
        kError_Refused,
        /* The connection ended in the middle of a message */
        kError_Truncated
    };

    static const size_t kDefaultMaxHeadersSize = 64 * 1024;
    /* How many different headers a message can have */
    static const size_t kMaxHeadersCount      = 512;
    static const uint64_t kDefaultMaxBodySize = 2ULL * 1024 * 1024 * 1024;

    explicit HTTPParser(Type type);
    virtual ~HTTPParser();

    HTTPParser(const HTTPParser &)            = delete;
    HTTPParser &operator=(const HTTPParser &) = delete;

    /*
        Read |len| bytes of the connection. |used| is how many were read :
        all of them unless the status is kStatus_Message or
        kStatus_Upgrade. After kStatus_Error the parser reads nothing more
        until reset().
    */
    Status parse(const char *data, size_t len, size_t *used);

    /*
        The connection ended : kStatus_Message when that's the end of a
        message (a body without length), kStatus_Error when the message is
        cut, kStatus_NeedMore between two messages.
    */
    Status finish();

    /* Forget everything : the next byte starts a message */
    void reset();

    /* parse() or finish() is running */
    bool isParsing() const
    {
        return m_Parsing;
    }

    /* Something of a message was read, and the message isn't complete */
    bool inMessage() const
    {
        return m_InMessage;
    }

    Error getError() const
    {
        return m_Error;
    }

    /* A few words, for a log */
    const char *getErrorReason() const
    {
        return m_ErrorReason.c_str();
    }

    void setMaxHeadersSize(size_t size)
    {
        m_MaxHeadersSize = size;
    }

    void setMaxBodySize(uint64_t size)
    {
        m_MaxBodySize = size;
    }

    /*
        The message being read, or the one that was just completed (until
        the next call of parse())
    */
    const HTTPHeaders &headers() const
    {
        return m_Headers;
    }

    const char *getHeader(const char *name) const
    {
        return m_Headers.get(name);
    }

    /* A response */
    uint16_t getStatusCode() const
    {
        return m_StatusCode;
    }

    /* The reason of the status of a response, as it came ("OK", "Not Found") */
    const std::string &getStatusText() const
    {
        return m_StatusText;
    }

    /* A request : "GET", "POST"... and the target as it was sent */
    const char *getMethod() const;

    uint8_t getMethodId() const
    {
        return m_Method;
    }

    const std::string &getURL() const
    {
        return m_URL;
    }

    uint8_t getHTTPMajor() const
    {
        return m_HTTPMajor;
    }

    uint8_t getHTTPMinor() const
    {
        return m_HTTPMinor;
    }

    bool hasContentLength() const
    {
        return m_HasContentLength;
    }

    /* 0 without a Content-Length header */
    uint64_t getContentLength() const
    {
        return m_ContentLength;
    }

    bool isChunked() const
    {
        return m_Chunked;
    }

    /* How much of the body was read */
    uint64_t getBodySize() const
    {
        return m_BodySize;
    }

    /*
        The connection can be used for another message after this one
        (what the version and the Connection header of the message say).
        Known once the headers are read.
    */
    bool shouldKeepAlive() const
    {
        return m_KeepAlive;
    }

    /* The message asks for another protocol */
    bool isUpgrade() const
    {
        return m_Upgrade;
    }

protected:
    enum HeadersAction {
        kHeaders_Continue,
        /* The message has no body whatever its headers say (the response to a HEAD) */
        kHeaders_NoBody,
        /* Stop here : parse() returns kStatus_Error (kError_Refused) */
        kHeaders_Refuse
    };

    /* The first byte of a message was read */
    virtual void onHTTPMessageBegin()
    {
    }

    /* The start line and the headers are read */
    virtual HeadersAction onHTTPHeaders()
    {
        return kHeaders_Continue;
    }

    /* A part of the body, decoded. false stops : kStatus_Error (kError_Refused) */
    virtual bool onHTTPBody(const char *data, size_t len)
    {
        return true;
    }

private:
    static HTTPParser *From(llhttp_t *p)
    {
        return static_cast<HTTPParser *>(p->data);
    }

    static int OnMessageBegin(llhttp_t *p);
    static int OnURL(llhttp_t *p, const char *at, size_t len);
    static int OnStatus(llhttp_t *p, const char *at, size_t len);
    static int OnHeaderField(llhttp_t *p, const char *at, size_t len);
    static int OnHeaderValue(llhttp_t *p, const char *at, size_t len);
    static int OnHeaderValueComplete(llhttp_t *p);
    static int OnHeadersComplete(llhttp_t *p);
    static int OnBody(llhttp_t *p, const char *at, size_t len);
    static int OnMessageComplete(llhttp_t *p);

    static const llhttp_settings_t *Settings();

    bool countHeaderBytes(size_t len);
    void clearMessage();
    Status fail(Error error, const char *reason);

    llhttp_t m_Parser;
    Type m_Type;

    bool m_Parsing   = false;
    bool m_Finishing = false;
    /* reset() was called while parsing */
    bool m_Aborted = false;
    /* The message being read is complete */
    bool m_Complete  = false;
    bool m_InMessage = false;

    Error m_Error = kError_None;
    std::string m_ErrorReason;

    size_t m_MaxHeadersSize = kDefaultMaxHeadersSize;
    uint64_t m_MaxBodySize  = kDefaultMaxBodySize;

    HTTPHeaders m_Headers;
    std::string m_FieldName;
    std::string m_FieldValue;
    std::string m_URL;
    std::string m_StatusText;
    size_t m_HeadersSize = 0;

    uint16_t m_StatusCode    = 0;
    uint8_t m_Method         = 0;
    uint8_t m_HTTPMajor      = 0;
    uint8_t m_HTTPMinor      = 0;
    bool m_HasContentLength  = false;
    bool m_Chunked           = false;
    bool m_KeepAlive         = false;
    bool m_Upgrade           = false;
    bool m_HeadersDone       = false;
    uint64_t m_ContentLength = 0;
    uint64_t m_BodySize      = 0;
};
// }}}

} // namespace Net
} // namespace Nidium

#endif
