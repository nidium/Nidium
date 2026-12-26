/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "unittest.h"

#include <zlib.h>

#include <Net/HTTP.h>
#include <Net/HTTPDecoder.h>
#include <Net/HTTPParser.h>

using Nidium::Net::HTTPDecoder;
using Nidium::Net::HTTPHeaders;
using Nidium::Net::HTTPParser;
using Nidium::Net::HTTPRequest;
using Nidium::Net::HTTPURL;

// {{{ HTTPParser

namespace {

/* What a parser was given, message by message */
struct Message
{
    std::string url;
    std::string method;
    std::string body;
    int status     = 0;
    bool keepAlive = false;
    bool upgrade   = false;
    std::vector<HTTPHeaders::Field> headers;
};

class Reader : public HTTPParser
{
public:
    explicit Reader(Type type) : HTTPParser(type)
    {
    }

    std::vector<Message> m_Messages;
    std::string m_Body;
    HTTPParser::Status m_Last = kStatus_NeedMore;
    size_t m_Rest             = 0;

    bool m_NoBody          = false;
    bool m_RefuseHeaders   = false;
    bool m_ResetOnBody     = false;
    int m_HeadersCalls     = 0;
    int m_MessageBeginCalls = 0;

    /* Everything of |data|, |step| bytes at a time. Stops at an upgrade or an error */
    Status feed(const std::string &data, size_t step = 0)
    {
        size_t off = 0;

        if (step == 0) {
            step = data.size();
        }

        m_Rest = 0;

        while (off < data.size()) {
            size_t len  = std::min(step, data.size() - off);
            size_t used = 0;

            m_Last = this->parse(data.data() + off, len, &used);
            off += used;

            switch (m_Last) {
                case kStatus_Message:
                    this->keep();
                    break;
                case kStatus_Upgrade:
                    this->keep();
                    m_Rest = data.size() - off;
                    return m_Last;
                case kStatus_Error:
                case kStatus_Aborted:
                    m_Rest = data.size() - off;
                    return m_Last;
                default:
                    break;
            }
        }

        return m_Last;
    }

    void keep()
    {
        Message msg;

        msg.url       = this->getURL();
        msg.method    = this->getMethod() ? this->getMethod() : "";
        msg.status    = this->getStatusCode();
        msg.keepAlive = this->shouldKeepAlive();
        msg.upgrade   = this->isUpgrade();
        msg.headers   = this->headers().fields();
        msg.body      = m_Body;

        m_Body.clear();
        m_Messages.push_back(msg);
    }

protected:
    void onHTTPMessageBegin() override
    {
        m_MessageBeginCalls++;
    }

    HeadersAction onHTTPHeaders() override
    {
        m_HeadersCalls++;

        if (m_RefuseHeaders) {
            return kHeaders_Refuse;
        }

        return m_NoBody ? kHeaders_NoBody : kHeaders_Continue;
    }

    bool onHTTPBody(const char *data, size_t len) override
    {
        m_Body.append(data, len);

        if (m_ResetOnBody) {
            this->reset();
        }

        return true;
    }
};

const char *kRequests
    = "GET /one?a=1 HTTP/1.1\r\nHost: example\r\nX-A: 1\r\nx-a: 2\r\n\r\n"
      "POST /two HTTP/1.1\r\nContent-Length: 5\r\nContent-Type: text/plain\r\n\r\nhello"
      "PUT /three HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n"
      "3\r\nabc\r\n2;ext=1\r\nde\r\n0\r\nX-Trailer: t\r\n\r\n"
      "DELETE /four HTTP/1.0\r\n\r\n";

void CheckRequests(const Reader &reader)
{
    ASSERT_EQ(reader.m_Messages.size(), 4u);

    const Message &one = reader.m_Messages[0];
    EXPECT_EQ(one.method, "GET");
    EXPECT_EQ(one.url, "/one?a=1");
    EXPECT_TRUE(one.keepAlive);
    ASSERT_EQ(one.headers.size(), 2u);
    EXPECT_EQ(one.headers[0].name, "host");
    EXPECT_EQ(one.headers[1].name, "x-a");
    EXPECT_EQ(one.headers[1].value, "1, 2");
    EXPECT_EQ(one.body, "");

    const Message &two = reader.m_Messages[1];
    EXPECT_EQ(two.method, "POST");
    EXPECT_EQ(two.body, "hello");
    /* The headers of the message before aren't the ones of this one */
    ASSERT_EQ(two.headers.size(), 2u);
    EXPECT_EQ(two.headers[0].name, "content-length");

    /* The trailers aren't headers */
    const Message &three = reader.m_Messages[2];
    EXPECT_EQ(three.method, "PUT");
    EXPECT_EQ(three.body, "abcde");
    ASSERT_EQ(three.headers.size(), 1u);
    EXPECT_EQ(three.headers[0].name, "transfer-encoding");

    const Message &four = reader.m_Messages[3];
    EXPECT_EQ(four.method, "DELETE");
    EXPECT_EQ(four.url, "/four");
    EXPECT_FALSE(four.keepAlive);
}

} // namespace

TEST(HTTPParser, RequestsInOneRead)
{
    Reader reader(HTTPParser::kType_Request);

    EXPECT_EQ(reader.feed(kRequests), HTTPParser::kStatus_Message);
    EXPECT_FALSE(reader.inMessage());
    EXPECT_EQ(reader.m_MessageBeginCalls, 4);
    EXPECT_EQ(reader.m_HeadersCalls, 4);

    CheckRequests(reader);
}

/* However the bytes are cut, the messages are the same */
TEST(HTTPParser, RequestsInAnyNumberOfReads)
{
    for (size_t step : { 1, 2, 3, 7, 16, 61 }) {
        Reader reader(HTTPParser::kType_Request);

        EXPECT_EQ(reader.feed(kRequests, step), HTTPParser::kStatus_Message)
            << "by " << step;
        EXPECT_EQ(reader.m_HeadersCalls, 4) << "by " << step;

        CheckRequests(reader);
    }
}

TEST(HTTPParser, NeedMore)
{
    Reader reader(HTTPParser::kType_Request);

    EXPECT_FALSE(reader.inMessage());
    EXPECT_EQ(reader.feed("GET / HTTP/1.1\r\nHost: exam"),
              HTTPParser::kStatus_NeedMore);
    EXPECT_TRUE(reader.inMessage());
    EXPECT_EQ(reader.m_Messages.size(), 0u);

    /* The connection ends there */
    EXPECT_EQ(reader.finish(), HTTPParser::kStatus_Error);
    EXPECT_EQ(reader.getError(), HTTPParser::kError_Truncated);
}

TEST(HTTPParser, NotHTTP)
{
    Reader reader(HTTPParser::kType_Request);

    EXPECT_EQ(reader.feed("\x16\x03\x01\x02\x00\x01\x00\x01\xfc\x03\x03"),
              HTTPParser::kStatus_Error);
    EXPECT_EQ(reader.getError(), HTTPParser::kError_Syntax);
    EXPECT_STRNE(reader.getErrorReason(), "");

    /* It stays so */
    EXPECT_EQ(reader.feed("GET / HTTP/1.1\r\n\r\n"), HTTPParser::kStatus_Error);
    EXPECT_EQ(reader.m_Messages.size(), 0u);

    /* Until it's reset */
    reader.reset();
    EXPECT_EQ(reader.getError(), HTTPParser::kError_None);
    EXPECT_EQ(reader.feed("GET / HTTP/1.1\r\n\r\n"), HTTPParser::kStatus_Message);
    EXPECT_EQ(reader.m_Messages.size(), 1u);
}

TEST(HTTPParser, RequestSmuggling)
{
    /* A length and chunks, two lengths, a line feed alone in a header */
    for (const char *request :
         { "POST / HTTP/1.1\r\nContent-Length: 5\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n",
           "POST / HTTP/1.1\r\nContent-Length: 5\r\nContent-Length: 6\r\n\r\nhello!",
           "POST / HTTP/1.1\r\nContent-Length: 5x\r\n\r\nhello",
           "POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\n",
           "GET / HTTP/1.1\r\nX A: 1\r\n\r\n" }) {
        Reader reader(HTTPParser::kType_Request);

        EXPECT_EQ(reader.feed(request), HTTPParser::kStatus_Error) << request;
        EXPECT_EQ(reader.getError(), HTTPParser::kError_Syntax) << request;
    }
}

TEST(HTTPParser, HeadersLimit)
{
    std::string big = "GET / HTTP/1.1\r\nX-Big: " + std::string(2000, 'a') + "\r\n\r\n";

    {
        Reader reader(HTTPParser::kType_Request);

        reader.setMaxHeadersSize(1024);
        EXPECT_EQ(reader.feed(big, 100), HTTPParser::kStatus_Error);
        EXPECT_EQ(reader.getError(), HTTPParser::kError_HeadersTooLarge);
        EXPECT_EQ(reader.m_HeadersCalls, 0);
    }

    {
        /* A long URL counts, and so do many small headers */
        Reader reader(HTTPParser::kType_Request);
        std::string url = "GET /" + std::string(2000, 'a') + " HTTP/1.1\r\n\r\n";

        reader.setMaxHeadersSize(1024);
        EXPECT_EQ(reader.feed(url), HTTPParser::kStatus_Error);
        EXPECT_EQ(reader.getError(), HTTPParser::kError_HeadersTooLarge);

        reader.reset();

        std::string many = "GET / HTTP/1.1\r\n";
        for (int i = 0; i < 200; i++) {
            many += "X-" + std::to_string(i) + ": 1\r\n";
        }
        many += "\r\n";

        EXPECT_EQ(reader.feed(many, 50), HTTPParser::kStatus_Error);
        EXPECT_EQ(reader.getError(), HTTPParser::kError_HeadersTooLarge);
    }

    {
        /* A header that is empty counts for its line, and their number is limited */
        Reader reader(HTTPParser::kType_Request);
        std::string empty = "GET / HTTP/1.1\r\n";

        for (size_t i = 0; i <= HTTPParser::kMaxHeadersCount; i++) {
            empty += "h" + std::to_string(i) + ":\r\n";
        }
        empty += "\r\n";

        EXPECT_EQ(reader.feed(empty, 1000), HTTPParser::kStatus_Error);
        EXPECT_EQ(reader.getError(), HTTPParser::kError_HeadersTooLarge);

        /* The same one any number of times is one header */
        reader.reset();

        std::string same = "GET / HTTP/1.1\r\n";
        for (int i = 0; i < 2000; i++) {
            same += "a: 1\r\n";
        }
        same += "\r\n";

        EXPECT_EQ(reader.feed(same, 1000), HTTPParser::kStatus_Message);
        EXPECT_EQ(reader.headers().fields().size(), 1u);
    }

    {
        /* Trailers count too, though they aren't kept */
        Reader reader(HTTPParser::kType_Request);
        std::string trailers = "POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n";

        for (int i = 0; i < 400; i++) {
            trailers += "t" + std::to_string(i) + ": aaaa\r\n";
        }
        trailers += "\r\n";

        reader.setMaxHeadersSize(1024);
        EXPECT_EQ(reader.feed(trailers, 100), HTTPParser::kStatus_Error);
        EXPECT_EQ(reader.getError(), HTTPParser::kError_HeadersTooLarge);
    }

    {
        /* The limit is the one of each message, and the body doesn't count */
        Reader reader(HTTPParser::kType_Request);
        std::string ok = "POST / HTTP/1.1\r\nContent-Length: 2000\r\n\r\n" + std::string(2000, 'b');

        reader.setMaxHeadersSize(1024);
        EXPECT_EQ(reader.feed(ok + ok + ok, 300), HTTPParser::kStatus_Message);
        EXPECT_EQ(reader.m_Messages.size(), 3u);
    }
}

TEST(HTTPParser, BodyLimit)
{
    {
        /* Known from the headers : nothing of the body is read */
        Reader reader(HTTPParser::kType_Request);

        reader.setMaxBodySize(10);
        EXPECT_EQ(reader.feed("POST / HTTP/1.1\r\nContent-Length: 11\r\n\r\n01234567890"),
                  HTTPParser::kStatus_Error);
        EXPECT_EQ(reader.getError(), HTTPParser::kError_BodyTooLarge);
        EXPECT_EQ(reader.m_Body, "");
    }

    {
        Reader reader(HTTPParser::kType_Request);

        reader.setMaxBodySize(10);
        EXPECT_EQ(reader.feed("POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n"
                              "6\r\n012345\r\n6\r\n012345\r\n0\r\n\r\n"),
                  HTTPParser::kStatus_Error);
        EXPECT_EQ(reader.getError(), HTTPParser::kError_BodyTooLarge);
    }

    {
        Reader reader(HTTPParser::kType_Request);

        reader.setMaxBodySize(10);
        EXPECT_EQ(reader.feed("POST / HTTP/1.1\r\nContent-Length: 10\r\n\r\n0123456789"),
                  HTTPParser::kStatus_Message);
        EXPECT_EQ(reader.getBodySize(), 10u);
    }
}

TEST(HTTPParser, Upgrade)
{
    Reader reader(HTTPParser::kType_Request);
    std::string request = "GET /chat HTTP/1.1\r\nConnection: Upgrade\r\nUpgrade: websocket\r\n\r\n";

    /* What follows isn't read */
    EXPECT_EQ(reader.feed(request + "\x81\x05hello"), HTTPParser::kStatus_Upgrade);
    EXPECT_EQ(reader.m_Rest, 7u);
    ASSERT_EQ(reader.m_Messages.size(), 1u);
    EXPECT_TRUE(reader.m_Messages[0].upgrade);

    /* Declined : the connection goes on with HTTP */
    EXPECT_EQ(reader.feed("GET /next HTTP/1.1\r\n\r\n"), HTTPParser::kStatus_Message);
    ASSERT_EQ(reader.m_Messages.size(), 2u);
    EXPECT_EQ(reader.m_Messages[1].url, "/next");
    EXPECT_FALSE(reader.m_Messages[1].upgrade);
}

TEST(HTTPParser, Responses)
{
    Reader reader(HTTPParser::kType_Response);

    EXPECT_EQ(reader.feed("HTTP/1.1 103 Early Hints\r\nLink: </a>\r\n\r\n"
                          "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nX-Empty:\r\n\r\nok"
                          "HTTP/1.1 204 No Content\r\n\r\n"
                          "HTTP/1.1 304 Not Modified\r\nContent-Length: 100\r\n\r\n"
                          "HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n", 5),
              HTTPParser::kStatus_Message);

    ASSERT_EQ(reader.m_Messages.size(), 5u);
    EXPECT_EQ(reader.m_Messages[0].status, 103);
    EXPECT_EQ(reader.m_Messages[1].status, 200);
    EXPECT_EQ(reader.m_Messages[1].body, "ok");
    ASSERT_EQ(reader.m_Messages[1].headers.size(), 2u);
    EXPECT_EQ(reader.m_Messages[1].headers[1].name, "x-empty");
    EXPECT_EQ(reader.m_Messages[1].headers[1].value, "");
    EXPECT_EQ(reader.m_Messages[2].status, 204);
    EXPECT_EQ(reader.m_Messages[3].status, 304);
    EXPECT_TRUE(reader.m_Messages[3].keepAlive);
    EXPECT_EQ(reader.m_Messages[4].status, 404);
    EXPECT_FALSE(reader.m_Messages[4].keepAlive);
}

/* A body without a length ends with the connection */
TEST(HTTPParser, ResponseUntilTheEnd)
{
    Reader reader(HTTPParser::kType_Response);

    EXPECT_EQ(reader.feed("HTTP/1.1 200 OK\r\n\r\nsome ", 4), HTTPParser::kStatus_NeedMore);
    EXPECT_EQ(reader.feed("text"), HTTPParser::kStatus_NeedMore);
    EXPECT_FALSE(reader.shouldKeepAlive());
    EXPECT_EQ(reader.m_Messages.size(), 0u);

    EXPECT_EQ(reader.finish(), HTTPParser::kStatus_Message);
    EXPECT_EQ(reader.m_Body, "some text");

    /* With a length, it's cut */
    reader.reset();
    reader.m_Body.clear();
    EXPECT_EQ(reader.feed("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nsome"),
              HTTPParser::kStatus_NeedMore);
    EXPECT_EQ(reader.finish(), HTTPParser::kStatus_Error);
    EXPECT_EQ(reader.getError(), HTTPParser::kError_Truncated);

    /* Nothing between two messages : not an error */
    reader.reset();
    EXPECT_EQ(reader.finish(), HTTPParser::kStatus_NeedMore);
}

/* The response to a HEAD has the headers of a body it doesn't have */
TEST(HTTPParser, ResponseWithoutBody)
{
    Reader reader(HTTPParser::kType_Response);

    reader.m_NoBody = true;

    EXPECT_EQ(reader.feed("HTTP/1.1 200 OK\r\nContent-Length: 1000\r\n\r\n"
                          "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"),
              HTTPParser::kStatus_Message);
    ASSERT_EQ(reader.m_Messages.size(), 2u);
    EXPECT_TRUE(reader.m_Messages[0].keepAlive);
    EXPECT_EQ(reader.m_Messages[0].body, "");
}

TEST(HTTPParser, Hooks)
{
    {
        Reader reader(HTTPParser::kType_Request);

        reader.m_RefuseHeaders = true;
        EXPECT_EQ(reader.feed("POST / HTTP/1.1\r\nContent-Length: 2\r\n\r\nok"),
                  HTTPParser::kStatus_Error);
        EXPECT_EQ(reader.getError(), HTTPParser::kError_Refused);
        EXPECT_EQ(reader.m_Body, "");
    }

    {
        /* reset() while it parses : the rest of what was given is dropped */
        Reader reader(HTTPParser::kType_Response);

        reader.m_ResetOnBody = true;
        EXPECT_EQ(reader.feed("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
                              "1\r\na\r\n1\r\nb\r\n1\r\nc\r\n"),
                  HTTPParser::kStatus_Aborted);
        EXPECT_EQ(reader.m_Body, "a");
        EXPECT_FALSE(reader.isParsing());
        EXPECT_FALSE(reader.inMessage());

        /* And it reads the next message */
        reader.m_ResetOnBody = false;
        reader.m_Body.clear();
        EXPECT_EQ(reader.feed("HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok"),
                  HTTPParser::kStatus_Message);
        EXPECT_EQ(reader.m_Messages.back().body, "ok");
    }
}

TEST(HTTPParser, HeaderNamesAndValues)
{
    EXPECT_TRUE(HTTPHeaders::IsValidName("X-Custom_1", 10));
    EXPECT_FALSE(HTTPHeaders::IsValidName("", 0));
    EXPECT_FALSE(HTTPHeaders::IsValidName("X A", 3));
    EXPECT_FALSE(HTTPHeaders::IsValidName("X:A", 3));
    EXPECT_FALSE(HTTPHeaders::IsValidName("X\r\nA", 4));

    EXPECT_TRUE(HTTPHeaders::IsValidValue("", 0));
    EXPECT_TRUE(HTTPHeaders::IsValidValue("a b\tc \xE9", 7));
    EXPECT_FALSE(HTTPHeaders::IsValidValue("a\r\nX-Injected: 1", 16));
    EXPECT_FALSE(HTTPHeaders::IsValidValue("a\nb", 3));
    EXPECT_FALSE(HTTPHeaders::IsValidValue("a\0b", 3));
}

// }}}

// {{{ HTTPURL

TEST(HTTPURL, Parse)
{
    HTTPURL url;

    ASSERT_TRUE(HTTPURL::Parse("http://Example.com/a/../b?q=1#frag", HTTPURL::kFamily_HTTP, &url));
    EXPECT_EQ(url.host, "example.com");
    EXPECT_EQ(url.port, 80);
    EXPECT_FALSE(url.secure);
    EXPECT_EQ(url.path, "/b?q=1");
    EXPECT_EQ(url.authority(), "example.com");

    ASSERT_TRUE(HTTPURL::Parse("https://example.com", HTTPURL::kFamily_HTTP, &url));
    EXPECT_EQ(url.port, 443);
    EXPECT_TRUE(url.secure);
    EXPECT_EQ(url.path, "/");

    /* A query without a path */
    ASSERT_TRUE(HTTPURL::Parse("http://example.com:8080?q=1", HTTPURL::kFamily_HTTP, &url));
    EXPECT_EQ(url.port, 8080);
    EXPECT_EQ(url.path, "/?q=1");
    EXPECT_EQ(url.authority(), "example.com:8080");

    /* No scheme : the one of the family */
    ASSERT_TRUE(HTTPURL::Parse("example.com:8080/path", HTTPURL::kFamily_HTTP, &url));
    EXPECT_EQ(url.host, "example.com");
    EXPECT_EQ(url.port, 8080);
    EXPECT_EQ(url.path, "/path");

    ASSERT_TRUE(HTTPURL::Parse("127.0.0.1", HTTPURL::kFamily_HTTP, &url));
    EXPECT_EQ(url.host, "127.0.0.1");
    EXPECT_EQ(url.port, 80);

    ASSERT_TRUE(HTTPURL::Parse("http://user:p%40ss@example.com/", HTTPURL::kFamily_HTTP, &url));
    EXPECT_EQ(url.username, "user");
    EXPECT_EQ(url.password, "p@ss");
    EXPECT_EQ(url.host, "example.com");
    EXPECT_EQ(url.href.find("user"), std::string::npos);

    ASSERT_TRUE(HTTPURL::Parse("http://[::1]:8080/", HTTPURL::kFamily_HTTP, &url));
    EXPECT_EQ(url.host, "::1");
    EXPECT_EQ(url.authority(), "[::1]:8080");

    /* What a request line can't have is encoded */
    ASSERT_TRUE(HTTPURL::Parse("http://example.com/a b\r\nX: 1", HTTPURL::kFamily_HTTP, &url));
    EXPECT_EQ(url.path.find(' '), std::string::npos);
    EXPECT_EQ(url.path.find('\n'), std::string::npos);

    EXPECT_FALSE(HTTPURL::Parse("", HTTPURL::kFamily_HTTP, &url));
    EXPECT_FALSE(HTTPURL::Parse("http://", HTTPURL::kFamily_HTTP, &url));
    EXPECT_FALSE(HTTPURL::Parse("http://example.com:99999/", HTTPURL::kFamily_HTTP, &url));
    EXPECT_FALSE(HTTPURL::Parse("ftp://example.com/", HTTPURL::kFamily_HTTP, &url));
    EXPECT_FALSE(HTTPURL::Parse("ws://example.com/", HTTPURL::kFamily_HTTP, &url));
    EXPECT_FALSE(HTTPURL::Parse("file:///etc/passwd", HTTPURL::kFamily_HTTP, &url));
}

TEST(HTTPURL, WebSocket)
{
    HTTPURL url;

    ASSERT_TRUE(HTTPURL::Parse("ws://example.com/chat", HTTPURL::kFamily_WebSocket, &url));
    EXPECT_EQ(url.port, 80);
    EXPECT_FALSE(url.secure);
    EXPECT_EQ(url.path, "/chat");

    ASSERT_TRUE(HTTPURL::Parse("wss://example.com", HTTPURL::kFamily_WebSocket, &url));
    EXPECT_EQ(url.port, 443);
    EXPECT_TRUE(url.secure);

    ASSERT_TRUE(HTTPURL::Parse("example.com:9000", HTTPURL::kFamily_WebSocket, &url));
    EXPECT_EQ(url.port, 9000);
    EXPECT_FALSE(url.secure);

    EXPECT_FALSE(HTTPURL::Parse("http://example.com/", HTTPURL::kFamily_WebSocket, &url));
}

TEST(HTTPURL, Resolve)
{
    HTTPURL base, url;

    ASSERT_TRUE(HTTPURL::Parse("http://example.com:8080/a/b/c?q=1", HTTPURL::kFamily_HTTP, &base));

    ASSERT_TRUE(base.resolve("../d", HTTPURL::kFamily_HTTP, &url));
    EXPECT_EQ(url.path, "/a/d");
    EXPECT_TRUE(url.sameOrigin(base));

    ASSERT_TRUE(base.resolve("/e?x=2", HTTPURL::kFamily_HTTP, &url));
    EXPECT_EQ(url.path, "/e?x=2");

    ASSERT_TRUE(base.resolve("?x=3", HTTPURL::kFamily_HTTP, &url));
    EXPECT_EQ(url.path, "/a/b/c?x=3");

    ASSERT_TRUE(base.resolve("//other.example/f", HTTPURL::kFamily_HTTP, &url));
    EXPECT_EQ(url.host, "other.example");
    EXPECT_EQ(url.port, 80);
    EXPECT_FALSE(url.sameOrigin(base));

    ASSERT_TRUE(base.resolve("https://example.com:8080/", HTTPURL::kFamily_HTTP, &url));
    EXPECT_FALSE(url.sameOrigin(base));

    EXPECT_FALSE(base.resolve("ftp://example.com/", HTTPURL::kFamily_HTTP, &url));
    EXPECT_FALSE(base.resolve("javascript:alert(1)", HTTPURL::kFamily_HTTP, &url));
}

// }}}

// {{{ HTTPRequest

namespace {

std::string HeadersOf(const HTTPRequest &req)
{
    buffer *data = req.getHeadersData();
    std::string out(reinterpret_cast<char *>(data->data), data->used);

    buffer_destroy(data);

    return out;
}

bool Has(const std::string &text, const char *what)
{
    return text.find(what) != std::string::npos;
}

} // namespace

TEST(HTTPRequest, Headers)
{
    HTTPRequest req("http://example.com:8080/new.html");

    ASSERT_TRUE(req.isValid());
    EXPECT_STREQ(req.getHost(), "example.com");
    EXPECT_STREQ(req.getPath(), "/new.html");
    EXPECT_EQ(req.getPort(), 8080);
    EXPECT_FALSE(req.isSSL());

    EXPECT_TRUE(req.setHeader("Pragma", "no-cache"));
    EXPECT_STREQ(req.getHeader("pragma"), "no-cache");
    EXPECT_TRUE(req.setHeader("PRAGMA", "other"));
    EXPECT_STREQ(req.getHeader("Pragma"), "other");

    /* A line feed would start another header, or another request */
    EXPECT_FALSE(req.setHeader("X-A", "1\r\nX-Injected: 1"));
    EXPECT_FALSE(req.setHeader("X A", "1"));
    EXPECT_TRUE(req.getHeader("X-A") == NULL);

    std::string head = HeadersOf(req);

    EXPECT_EQ(head.find("GET /new.html HTTP/1.1\r\n"), 0u);
    EXPECT_TRUE(Has(head, "\r\nHost: example.com:8080\r\n"));
    EXPECT_TRUE(Has(head, "\r\nPragma: other\r\n"));
    EXPECT_FALSE(Has(head, "Content-Length"));
    EXPECT_FALSE(Has(head, "Injected"));
    EXPECT_EQ(head.substr(head.size() - 4), "\r\n\r\n");

    req.recycle();
    EXPECT_TRUE(req.getHeader("Pragma") == NULL);
}

TEST(HTTPRequest, Body)
{
    HTTPRequest req("http://example.com/form");

    /* The length is the one of the body, whatever was asked */
    req.m_Method = HTTPRequest::kHTTPMethod_Post;
    req.setHeader("Content-Length", "999");
    req.setHeader("Transfer-Encoding", "chunked");
    req.setData(strdup("a=1"), 3);

    std::string head = HeadersOf(req);

    EXPECT_EQ(head.find("POST /form HTTP/1.1\r\n"), 0u);
    EXPECT_TRUE(Has(head, "\r\nHost: example.com\r\n"));
    EXPECT_TRUE(Has(head, "\r\nContent-Length: 3\r\n"));
    EXPECT_FALSE(Has(head, "999"));
    EXPECT_FALSE(Has(head, "chunked"));

    /* A POST without a body says so */
    req.clearData();
    EXPECT_TRUE(Has(HeadersOf(req), "\r\nContent-Length: 0\r\n"));

    EXPECT_TRUE(req.setPath("/other?x=1"));
    EXPECT_STREQ(req.getPath(), "/other?x=1");
    EXPECT_FALSE(req.setPath("http://other.example/"));
    EXPECT_STREQ(req.getHost(), "example.com");
}

TEST(HTTPRequest, Redirect)
{
    HTTPRequest req("http://user:secret@example.com/a/form");

    req.m_Method = HTTPRequest::kHTTPMethod_Post;
    req.setHeader("Authorization", "token");
    req.setHeader("Cookie", "id=1");
    req.setHeader("Host", "first.example");
    req.setHeader("X-Kept", "1");
    req.setData(strdup("a=1"), 3);

    /* 307 : the same request somewhere else on the server */
    ASSERT_TRUE(req.redirect("../b", 307));
    EXPECT_STREQ(req.getPath(), "/b");
    EXPECT_TRUE(req.hasBody());
    EXPECT_STREQ(req.getHeader("Authorization"), "token");

    /* 303 : a GET */
    ASSERT_TRUE(req.redirect("/c", 303));
    EXPECT_EQ(req.m_Method, HTTPRequest::kHTTPMethod_Get);
    EXPECT_FALSE(req.hasBody());
    EXPECT_FALSE(Has(HeadersOf(req), "Content-Length"));

    /* Another server doesn't get what is secret */
    ASSERT_TRUE(req.redirect("https://other.example/d", 302));
    EXPECT_STREQ(req.getHost(), "other.example");
    EXPECT_TRUE(req.isSSL());
    EXPECT_EQ(req.getPort(), 443);
    EXPECT_TRUE(req.getHeader("Authorization") == NULL);
    EXPECT_TRUE(req.getHeader("Cookie") == NULL);
    EXPECT_STREQ(req.getHeader("X-Kept"), "1");
    EXPECT_TRUE(Has(HeadersOf(req), "\r\nHost: other.example\r\n"));
    EXPECT_FALSE(Has(HeadersOf(req), "Authorization"));

    EXPECT_FALSE(req.redirect("ftp://other.example/", 302));
}

TEST(HTTPRequest, Credentials)
{
    HTTPRequest req("http://user:p%40ss@example.com/");

    /* user:p@ss */
    EXPECT_TRUE(Has(HeadersOf(req), "\r\nAuthorization: Basic dXNlcjpwQHNz\r\n"));

    /* The header of the application wins */
    req.setHeader("Authorization", "Bearer token");

    std::string head = HeadersOf(req);
    EXPECT_TRUE(Has(head, "\r\nAuthorization: Bearer token\r\n"));
    EXPECT_FALSE(Has(head, "Basic"));
}

TEST(HTTPRequest, Methods)
{
    HTTPRequest::HTTPMethod method;

    EXPECT_TRUE(HTTPRequest::MethodFromName("patch", &method));
    EXPECT_EQ(method, HTTPRequest::kHTTPMethod_Patch);
    EXPECT_STREQ(HTTPRequest::MethodName(method), "PATCH");
    EXPECT_TRUE(HTTPRequest::MethodFromName("OPTIONS", &method));
    EXPECT_FALSE(HTTPRequest::MethodFromName("BREW", &method));
    EXPECT_FALSE(HTTPRequest::MethodFromName("GET /x HTTP/1.1\r\nX:", &method));

    HTTPRequest invalid("http://");
    EXPECT_FALSE(invalid.isValid());
}

// }}}

TEST(HTTPRequest, AcceptEncoding)
{
    HTTPRequest req("http://example.com/");

    EXPECT_TRUE(Has(HeadersOf(req), "\r\nAccept-Encoding: gzip, deflate\r\n"));
    EXPECT_TRUE(Has(HeadersOf(HTTPRequest("https://example.com/")), "\r\nAccept-Encoding: gzip, deflate, br\r\n"));

    /* A part of what is compressed is of no use */
    req.setHeader("Range", "bytes=10-");
    EXPECT_TRUE(Has(HeadersOf(req), "\r\nAccept-Encoding: identity\r\n"));

    req.setHeader("accept-encoding", "br");
    std::string head = HeadersOf(req);
    EXPECT_TRUE(Has(head, "\r\nAccept-Encoding: br\r\n"));
    EXPECT_FALSE(Has(head, "identity"));
}

// {{{ HTTPDecoder
namespace {

const int kGzip = 16 + MAX_WBITS, kZlib = MAX_WBITS, kRaw = -MAX_WBITS;

std::string Compress(const std::string &data, int bits, int level = Z_DEFAULT_COMPRESSION)
{
    z_stream z = {};
    std::string out(data.size() + data.size() / 100 + 1024, '\0');

    EXPECT_EQ(deflateInit2(&z, level, Z_DEFLATED, bits, 8, Z_DEFAULT_STRATEGY), Z_OK);
    z.next_in   = reinterpret_cast<Bytef *>(const_cast<char *>(data.data()));
    z.avail_in  = static_cast<uInt>(data.size());
    z.next_out  = reinterpret_cast<Bytef *>(&out[0]);
    z.avail_out = static_cast<uInt>(out.size());
    EXPECT_EQ(deflate(&z, Z_FINISH), Z_STREAM_END);
    out.resize(z.total_out);
    deflateEnd(&z);

    return out;
}

struct Decoded
{
    std::string body;
    bool valid    = true;
    bool complete = false;
};

/* |data| in two parts, cut at |cut|, or |step| bytes at a time */
Decoded Decode(const char *encoding, const std::string &data, size_t cut, size_t step = 0)
{
    std::unique_ptr<HTTPDecoder> decoder = HTTPDecoder::Create(encoding);
    Decoded ret;
    size_t off = 0;

    while (off < data.size() && ret.valid) {
        size_t len     = step ? std::min(step, data.size() - off) : (off < cut ? cut : data.size() - off);
        const char *in = data.data() + off;

        off += len;

        for (;;) {
            const char *out;
            size_t outLen;

            ret.valid = decoder->decode(&in, &len, &out, &outLen);
            if (!ret.valid || outLen == 0) {
                break;
            }
            ret.body.append(out, outLen);
        }

        if (ret.valid) {
            EXPECT_EQ(len, 0u);
        }
    }

    ret.complete = decoder->isComplete();

    return ret;
}

} // namespace

TEST(HTTPDecoder, Encodings)
{
    for (const char *name : { "gzip", "GZIP", "x-gzip", "deflate", "br" }) {
        EXPECT_TRUE(HTTPDecoder::Create(name) != nullptr) << name;
    }
    for (const char *name : { "", "identity", "zstd", "gzip, br" }) {
        EXPECT_TRUE(HTTPDecoder::Create(name) == nullptr) << name;
    }
    EXPECT_TRUE(HTTPDecoder::Create(NULL) == nullptr);

    /* No body at all (a 304) is one */
    EXPECT_TRUE(HTTPDecoder::Create("gzip")->isComplete());
}

TEST(HTTPDecoder, CutAnywhere)
{
    std::string text;
    for (int i = 0; i < 100; i++) {
        text += "line " + std::to_string(i * i) + "\n";
    }

    for (int level : { 0, 1, 9 }) {
        for (int bits : { kGzip, kZlib, kRaw }) {
            const char *name = bits == kGzip ? "gzip" : "deflate";
            std::string data = Compress(text, bits, level);

            for (size_t cut = 0; cut <= data.size(); cut++) {
                Decoded got = Decode(name, data, cut);
                ASSERT_TRUE(got.valid && got.complete && got.body == text) << bits << " " << level << " " << cut;

                /* Truncated there */
                if (cut > 0 && cut < data.size()) {
                    got = Decode(name, data.substr(0, cut), cut);
                    ASSERT_TRUE(got.valid && !got.complete) << bits << " " << level << " " << cut;
                }
            }
            EXPECT_EQ(Decode(name, data, 0, 1).body, text);
        }
    }
}

TEST(HTTPDecoder, Large)
{
    /* Compressible and not, over the size of a part, and what gives the most */
    std::string mixed, zeros(5 * 1024 * 1024, '\0');
    unsigned int seed = 1;
    for (int i = 0; i < 300000; i++) {
        seed = seed * 1103515245 + 12345;
        mixed += static_cast<char>(i % 3 ? seed >> 16 : 'a');
    }

    for (const std::string &text : { mixed, zeros, std::string(32 * 1024, 'x'), std::string() }) {
        std::string data = Compress(text, kGzip, 9);
        EXPECT_LE(text.size(), HTTPDecoder::Create("gzip")->maxSize(data.size()));

        for (size_t step : { size_t(0), size_t(1000), size_t(65536) }) {
            Decoded got = Decode("gzip", data, 0, step);
            EXPECT_TRUE(got.valid && got.complete && got.body == text) << text.size() << " " << step;
        }
    }
}

TEST(HTTPDecoder, Invalid)
{
    std::string text(1000, 'a');
    std::string data = Compress(text + "b", kGzip);

    EXPECT_FALSE(Decode("gzip", "this isn't compressed", 0).valid);
    EXPECT_FALSE(Decode("deflate", "\xff\xff\xff\xff", 0).valid);

    /* The checksum */
    std::string corrupt = data;
    corrupt[corrupt.size() - 6] ^= 1;
    EXPECT_FALSE(Decode("gzip", corrupt, 0).valid);
}

TEST(HTTPDecoder, WhatFollows)
{
    std::string one = Compress("one", kGzip), two = Compress("two", kGzip);

    /* Several gzips are one body, and what isn't one is ignored */
    for (const std::string &rest : { std::string(), std::string(10, '\0'), std::string("garbage\x1f") }) {
        std::string data = one + two + rest;

        for (size_t cut = 0; cut <= data.size(); cut++) {
            Decoded got = Decode("gzip", data, cut);
            EXPECT_TRUE(got.valid && got.complete && got.body == "onetwo") << rest << " " << cut;
        }
        EXPECT_EQ(Decode("gzip", data, 0, 1).body, "onetwo");
    }

    EXPECT_FALSE(Decode("gzip", one + two.substr(0, 5), 0).complete);
}

static std::string FromHex(const char *hex)
{
    std::string out;
    for (; *hex; hex += 2) {
        out += static_cast<char>(std::stoi(std::string(hex, 2), NULL, 16));
    }

    return out;
}

/* What the brotli command gave : there is only the decoder here */
TEST(HTTPDecoder, Brotli)
{
    std::string lines, words;
    for (int i = 0; i < 100; i++) {
        lines += "line " + std::to_string(i * i) + "\n";
    }
    for (int i = 0; i < 3; i++) {
        /* Its dictionary has these */
        words += "the time of the people and their government, information about the available services. ";
    }

    const struct
    {
        std::string text;
        std::string data;
    } tests[] = {
        /* -q 11, -q 1 */
        { lines, FromHex("1fb903c0c41bfaefbb902cfcf375cf40b668f7d33df880a4f1a43f8d0781872c7c82206ba2d72f7cf0bcb8bc7a33dc5a3d66"
                         "bb3bdec72fb1f5568e7dd2dd24eda5ddd7466ec20c5cf63eb76afb53b4cff4d5feb9332b709a3f21f7b9e286b4d498946d2b"
                         "0a20473f766e9d8ca045865003336801017dd8a19599811627e49a988f02f8a2b36b3a46435ab3e1abc87e5881599878362a"
                         "ff88d6ffa9ea04673219b0a12f77d7f9d890d63436f5ed2ace11a023c7e2769329b4c4302af0efc007") },
        { lines, FromHex("8fdc010080aaaaaaeaff6e97931d8ec28bb0881c0f7e70000707abeef9eab633c01e0c3ec10f82e79cea718f901a55f6fbfb"
                         "fe3f6f3d9f7f024fe3797821df2f369e9a4defac18cf65582846e414bdb690770b4734c94cec29eede3ed178295cd3ec6463"
                         "79b19a583d9801668ab387f312970b8f1def1ea124104a15014211da2fd00e410e4f9b3e3b8733670849eb9cfc089b28e132"
                         "26960b227ab8585ef751657f1f5d892cf61d62e6e7ec9efbfe3c4ed49d4bb84da21e923492ac1be5e5d2f823ad67d2e540ae"
                         "6cc8f442568664e74a4ed6e4c91f5dc9d5d512358aa35697d4ae973a77a8677ede2ea5de53c849715e94be4d193d94d54853"
                         "ba71bc5c237f7cd3e964cde44073d9e0fe0ed732435ae74a9bac69377fbc4eae634f74ee8eff2ee5e7f7fd7fdedbc233") },
        { words, FromHex("1f04018015a1d22b4d0e1c72c09e5cf50b28412e044d52b9603c562570d6c2ebe602a0728ee200") },
        { "", FromHex("3f") },
    };

    for (const auto &test : tests) {
        for (size_t cut = 0; cut <= test.data.size(); cut++) {
            Decoded got = Decode("br", test.data, cut);
            ASSERT_TRUE(got.valid && got.complete && got.body == test.text) << cut;

            if (cut > 0 && cut < test.data.size()) {
                got = Decode("br", test.data.substr(0, cut), cut);
                ASSERT_TRUE(got.valid && !got.complete) << cut;
            }
        }
        EXPECT_EQ(Decode("br", test.data, 0, 1).body, test.text);
        /* What follows is ignored */
        EXPECT_EQ(Decode("br", test.data + "garbage", 0).body, test.text);
    }

    /* 5 MB of zeros : far more than what gzip can give for a byte */
    std::string zeros = FromHex("9fffff4ff82700e2b14020f7fe09");
    Decoded got       = Decode("br", zeros, 0);
    EXPECT_TRUE(got.valid && got.complete && got.body == std::string(5 * 1024 * 1024, '\0'));
    EXPECT_EQ(HTTPDecoder::Create("br")->maxSize(zeros.size()), UINT64_MAX);

    EXPECT_FALSE(Decode("br", "this isn't compressed", 0).valid);
}
// }}}
