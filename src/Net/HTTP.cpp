/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Net/HTTP.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <limits.h>
#include <string.h>

#include <ada.h>

#include "Core/Utils.h"
#include "Core/Port.h"

using Nidium::Core::Utils;

namespace Nidium {
namespace Net {

// {{{ Preamble
const char *HTTP::HTTPErrorDescription[_ERROR_END_]
    = { "Unknown error",         "Timeout",
        "Invalid response",      "Disconnected",
        "Socket error",          "Failed to parse response",
        "Max redirect exceeded", "Invalid certificate" };

static bool EndsWith(const std::string &str, const char *suffix)
{
    size_t len = strlen(suffix);

    return str.size() >= len && str.compare(str.size() - len, len, suffix) == 0;
}

static std::string Trimmed(const char *start, const char *end)
{
    while (start < end && (*start == ' ' || *start == '\t')) {
        start++;
    }

    while (end > start && (end[-1] == ' ' || end[-1] == '\t')) {
        end--;
    }

    return std::string(start, end - start);
}

static void Lower(std::string &str)
{
    for (char &c : str) {
        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';
        }
    }
}

static HTTP::DataType DataTypeOf(const std::string &type)
{
    if (type == "application/json" || EndsWith(type, "+json")) {
        return HTTP::DATA_JSON;
    }

    if (type.compare(0, 5, "text/") == 0 || type == "application/javascript"
        || type == "application/x-javascript" || type == "application/xml"
        || type == "application/x-www-form-urlencoded"
        || EndsWith(type, "+xml")) {
        return HTTP::DATA_STRING;
    }

    if (type == "image/jpeg" || type == "image/png" || type == "image/webp"
        || type == "image/gif") {
        return HTTP::DATA_IMAGE;
    }

    if (type.compare(0, 6, "audio/") == 0 || type == "video/ogg") {
        return HTTP::DATA_AUDIO;
    }

    if (type == "application/octet-stream") {
        return HTTP::DATA_BINARY;
    }

    return HTTP::DATA_NULL;
}
// }}}

// {{{ HTTPURL
static bool HasScheme(const char *url)
{
    const char *sep = strstr(url, "://");

    if (sep == nullptr || sep == url) {
        return false;
    }

    /* "host/path?to=http://other" has none */
    for (const char *c = url; c < sep; c++) {
        if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z')
              || (c > url
                  && ((*c >= '0' && *c <= '9') || *c == '+' || *c == '-'
                      || *c == '.')))) {
            return false;
        }
    }

    return true;
}

static bool FromAda(const ada::url_aggregator &url,
                    HTTPURL::Family family,
                    HTTPURL *out)
{
    std::string_view protocol = url.get_protocol();
    bool secure;

    if (family == HTTPURL::kFamily_HTTP) {
        if (protocol != "http:" && protocol != "https:") {
            return false;
        }
        secure = protocol == "https:";
    } else {
        if (protocol != "ws:" && protocol != "wss:") {
            return false;
        }
        secure = protocol == "wss:";
    }

    std::string_view hostname = url.get_hostname();

    if (hostname.empty()) {
        return false;
    }

    /* An IPv6 address is between brackets in a URL only */
    if (hostname.size() > 2 && hostname.front() == '['
        && hostname.back() == ']') {
        hostname = hostname.substr(1, hostname.size() - 2);
    }

    std::string_view port = url.get_port();

    out->secure = secure;
    out->host.assign(hostname);
    out->port = port.empty()
                    ? (secure ? 443 : 80)
                    : static_cast<uint16_t>(atoi(std::string(port).c_str()));

    out->path.assign(url.get_pathname());
    if (out->path.empty()) {
        out->path = "/";
    }
    out->path.append(url.get_search());

    std::string_view username = url.get_username();
    std::string_view password = url.get_password();

    out->username = ada::unicode::percent_decode(username, username.find('%'));
    out->password = ada::unicode::percent_decode(password, password.find('%'));

    /* What is sent or shown has neither the credentials nor the fragment */
    ada::url_aggregator plain = url;

    plain.set_username("");
    plain.set_password("");
    plain.set_hash("");

    out->href.assign(plain.get_href());

    return true;
}

bool HTTPURL::Parse(const char *url, Family family, HTTPURL *out)
{
    std::string input(url);

    if (!HasScheme(url)) {
        input.insert(0, family == kFamily_HTTP ? "http://" : "ws://");
    }

    auto parsed = ada::parse<ada::url_aggregator>(input);

    if (!parsed) {
        return false;
    }

    return FromAda(parsed.value(), family, out);
}

bool HTTPURL::resolve(const char *reference, Family family, HTTPURL *out) const
{
    auto base = ada::parse<ada::url_aggregator>(href);

    if (!base) {
        return false;
    }

    /* What is asked on the same server is asked by the same user */
    if (!username.empty() || !password.empty()) {
        base->set_username(username);
        base->set_password(password);
    }

    auto parsed = ada::parse<ada::url_aggregator>(std::string(reference),
                                                  &base.value());

    if (!parsed) {
        return false;
    }

    return FromAda(parsed.value(), family, out);
}

std::string HTTPURL::authority() const
{
    std::string ret
        = host.find(':') != std::string::npos ? "[" + host + "]" : host;

    if (!this->isDefaultPort()) {
        ret += ":" + std::to_string(port);
    }

    return ret;
}
// }}}

// {{{ HTTP callbacks (connect/disconnect/read)
void HTTP::OnConnected(ape_socket *s, ape_global *ape, void *arg)
{
    HTTP *nhttp = static_cast<HTTP *>(s->ctx);

    if (nhttp == NULL || s != nhttp->m_CurrentSock) {
        return;
    }

    nhttp->m_Connected = true;

    if (nhttp->m_Requesting) {
        nhttp->sendRequest();
    }
}

void HTTP::OnDisconnect(ape_socket *s, ape_global *ape, void *arg)
{
    HTTP *nhttp = static_cast<HTTP *>(s->ctx);

    if (nhttp == NULL || s != nhttp->m_CurrentSock) {
        return;
    }

    /* Only known until this callback returns */
    const char *error = APE_socket_get_verify_error(s);

    s->ctx               = NULL;
    nhttp->m_CurrentSock = NULL;
    nhttp->m_Connected   = false;

    if (!nhttp->m_Requesting) {
        /* The server closed a connection that was kept for a next request */
        return;
    }

    nhttp->disconnected(error, APE_socket_is_broken(s));
}

void HTTP::OnRead(ape_socket *s,
                  const uint8_t *data,
                  size_t len,
                  ape_global *ape,
                  void *arg)
{
    HTTP *nhttp = static_cast<HTTP *>(s->ctx);

    if (nhttp == NULL || s != nhttp->m_CurrentSock) {
        return;
    }

    nhttp->read(reinterpret_cast<const char *>(data), len);
}

int HTTP::OnTimeout(void *arg)
{
    HTTP *nhttp = static_cast<HTTP *>(arg);

    uint64_t elapsed = Utils::GetTick(true) - nhttp->m_LastActivity;

    if (elapsed < nhttp->m_Timeout) {
        /* Something was received since : wait for what is left */
        return nhttp->m_Timeout - elapsed;
    }

    /* The timer ends with this call */
    nhttp->m_TimeoutTimer = 0;

    nhttp->stopRequest(true);

    return 0;
}
// }}}

// {{{ HTTP Implementation
HTTP::HTTP(ape_global *n)
    : HTTPParser(kType_Response), m_Ptr(NULL), m_Net(n), m_CurrentSock(NULL),
      m_Timeout(HTTP_DEFAULT_TIMEOUT), m_Delegate(NULL), m_FileSize(0),
      m_Request(NULL), m_MaxRedirect(8), m_FollowLocation(true)
{
    memset(&m_HTTP, 0, sizeof(m_HTTP));

    m_Redirect.enabled = false;
    m_Redirect.count   = 0;

    nidium_http_data_type = DATA_NULL;

    /*
        The limit of a body is the one of what is kept of it (onHTTPBody()) :
        a delegate that empties the buffer as it reads has none (a stream
        that never ends)
    */
    this->setMaxBodySize(UINT64_MAX);
}

void HTTP::setPrivate(void *ptr)
{
    m_Ptr = ptr;
}

void *HTTP::getPrivate()
{
    return m_Ptr;
}

void HTTP::clearHeld()
{
    m_Paused = false;

    m_Held.data.clear();
    m_Held.body = m_Held.end = m_Held.connectionEnded = false;
    m_Held.error = ERROR_NOERR;

    if (m_Held.timer) {
        APE_timer_clearbyid(m_Net, m_Held.timer, 1);
        m_Held.timer = 0;
    }
}

void HTTP::clearResponse()
{
    this->clearHeld();

    buffer_destroy(m_HTTP.m_Data);
    m_HTTP.m_Data = NULL;

    m_Decoder.reset();

    m_Redirect.enabled = false;
    m_Redirect.to.clear();

    m_Interim      = false;
    m_PendingError = ERROR_NOERR;
}

void HTTP::armTimeout()
{
    m_LastActivity = Utils::GetTick(true);

    if (m_TimeoutTimer || !m_Timeout) {
        return;
    }

    ape_timer_t *timer
        = APE_timer_create(m_Net, m_Timeout, HTTP::OnTimeout, this);

    APE_timer_unprotect(timer);
    m_TimeoutTimer = APE_timer_getid(timer);
}

void HTTP::clearTimeout()
{
    if (m_TimeoutTimer) {
        APE_timer_clearbyid(m_Net, m_TimeoutTimer, 1);
        m_TimeoutTimer = 0;
    }
}

/*
    Leave the socket : it's closed, and what happens to it isn't told
    anymore (a request can be started at once on another one)
*/
void HTTP::dropConnection(bool now)
{
    ape_socket *socket = m_CurrentSock;

    if (socket == NULL) {
        return;
    }

    m_CurrentSock = NULL;
    m_Connected   = false;
    socket->ctx   = NULL;

    if (now) {
        APE_socket_shutdown_now(socket);
    } else {
        APE_socket_shutdown(socket);
    }
}

void HTTP::pause()
{
    if (m_Paused || !m_Requesting) {
        return;
    }

    m_Paused = true;

    this->clearTimeout();

    if (m_CurrentSock) {
        APE_socket_pause_read(m_CurrentSock);
    }
}

void HTTP::resume()
{
    if (!m_Paused) {
        return;
    }

    m_Paused = false;

    this->armTimeout();

    if (m_Held.body || m_Held.end) {
        /* Before anything else is read : the socket is resumed after it */
        if (!m_Held.timer) {
            ape_timer_t *timer
                = APE_timer_create(m_Net, 0, HTTP::OnResume, this);

            APE_timer_unprotect(timer);
            m_Held.timer = APE_timer_getid(timer);
        }
    } else if (m_CurrentSock) {
        APE_socket_resume_read(m_CurrentSock);
    }
}

int HTTP::OnResume(void *arg)
{
    HTTP *nhttp = static_cast<HTTP *>(arg);

    /* The timer ends with this call */
    nhttp->m_Held.timer = 0;

    if (!nhttp->m_Paused) {
        nhttp->readHeld();
    }

    return 0;
}

/* Goes on with a response where pause() left it */
void HTTP::readHeld()
{
    if (m_Held.body) {
        std::string data    = std::move(m_Held.data);
        uint64_t generation = m_Generation;

        m_Held.data.clear();
        m_Held.body = false;

        if (!this->readBody(data.data(), data.size())) {
            this->fail(m_PendingError);

            return;
        }

        /* Stopped by the delegate, or paused again */
        if (generation != m_Generation || m_Paused) {
            return;
        }
    }

    /* Also at the end : the connection can be kept for another request */
    if (m_CurrentSock) {
        APE_socket_resume_read(m_CurrentSock);
    }

    if (m_Held.end) {
        m_Held.end = false;

        if (m_Held.error != ERROR_NOERR) {
            this->fail(m_Held.error);
        } else {
            this->responseEnded(m_Held.connectionEnded);
        }
    }
}

/* The end of the response waits for what is before it. false : nothing is held */
bool HTTP::holdEnd(bool connectionEnded, HTTPError error)
{
    if (!m_Paused && !m_Held.body) {
        return false;
    }

    m_Held.end             = true;
    m_Held.connectionEnded = connectionEnded;
    m_Held.error           = error;

    return true;
}

bool HTTP::createConnection()
{
    ape_socket *socket;

    if ((socket = APE_socket_new(m_Request->isSSL() ? APE_SOCKET_PT_SSL
                                                    : APE_SOCKET_PT_TCP,
                                 0, m_Net))
        == NULL) {

        ndm_log(NDM_LOG_ERROR, "HTTP", "Can't load socket (new)");
        return false;
    }

    APE_socket_set_verify(socket, m_Request->verifyCertificate());

    /* When it fails the socket is closed, and freed, by APE_socket_connect() */
    if (APE_socket_connect(socket, m_Request->getPort(), m_Request->getHost(),
                           0)
        == -1) {
        ndm_log(NDM_LOG_ERROR, "HTTP", "Can't connect (0)");
        return false;
    }

    socket->callbacks.on_connected  = HTTP::OnConnected;
    socket->callbacks.on_read       = HTTP::OnRead;
    socket->callbacks.on_disconnect = HTTP::OnDisconnect;

    socket->ctx = this;

    m_CurrentSock = socket;
    m_Connected   = false;
    m_Peer        = m_Request->getURL();

    return true;
}

void HTTP::sendRequest()
{
    ape_socket *s   = m_CurrentSock;
    buffer *headers = m_Request->getHeadersData();

    /*
        The body is copied if it can't be sent at once : the request can be
        gone (stopped, recycled) before the socket is done with it.
    */
    APE_socket_cork(s);
    APE_socket_write(s, headers->data, headers->used, APE_DATA_COPY);

    if (m_Request->hasBody() && m_Request->getDataLength()) {
        APE_socket_write(s, const_cast<char *>(m_Request->getData()),
                         m_Request->getDataLength(), APE_DATA_COPY);
    }
    APE_socket_uncork(s);

    buffer_destroy(headers);
}

bool HTTP::request(HTTPRequest *req,
                   HTTPDelegate *delegate,
                   bool forceNewConnection)
{
    if (!this->canDoRequest() || req == NULL || !req->isValid()) {
        return false;
    }

    /* A fresh request is given */
    if (m_Request && req != m_Request) {
        delete m_Request;
    }

    m_Request  = req;
    m_Delegate = delegate;

    delegate->m_HTTPRef = this;

    m_Redirect.count = 0;
    m_Retried        = false;

    return this->startRequest(forceNewConnection);
}

bool HTTP::startRequest(bool forceNewConnection)
{
    m_Generation++;

    this->clearTimeout();
    this->clearResponse();
    this->reset();

    m_FileSize             = 0;
    m_HTTP.m_StatusCode    = 0;
    m_HTTP.m_ContentLength = 0;

    /*
        A connection that is kept is used again for the same server, unless
        it's a secure one that wasn't verified and this request wants it to be.
    */
    bool reuse = m_CurrentSock != NULL && !forceNewConnection && m_Connected
                 && APE_socket_is_online(m_CurrentSock)
                 && m_Peer.sameOrigin(m_Request->getURL())
                 && !(m_Request->isSSL() && m_Request->verifyCertificate()
                      && !m_CurrentSock->SSL.verify);

    if (!reuse) {
        this->dropConnection(true);

        if (!this->createConnection()) {
            m_Requesting = false;

            return false;
        }
    }

    m_Path = m_Request->getURL().href;

    m_Requesting    = true;
    m_Reused        = reuse;
    m_ResponseBegan = false;

    this->armTimeout();

    if (reuse) {
        this->sendRequest();
    }

    return true;
}

void HTTP::read(const char *data, size_t len)
{
    if (!m_Requesting) {
        /*
            Nothing was asked. Whatever this is, it would be read as the
            response to the next request.
        */
        this->dropConnection(true);

        return;
    }

    m_LastActivity = Utils::GetTick(true);

    size_t off = 0;

    while (off < len) {
        size_t used   = 0;
        Status status = this->parse(data + off, len - off, &used);

        off += used;

        switch (status) {
            case kStatus_NeedMore:
            case kStatus_Aborted:
                /* Aborted : the request was stopped while it was read */
                return;
            case kStatus_Error: {
                HTTPError err = m_PendingError != ERROR_NOERR ? m_PendingError
                                                              : ERROR_RESPONSE;

                if (err == ERROR_RESPONSE) {
                    ndm_logf(NDM_LOG_ERROR, "HTTP",
                             "Invalid response from %s : %s",
                             m_Request->getHost(), this->getErrorReason());
                }

                if (!this->holdEnd(true, err)) {
                    this->fail(err);
                }

                return;
            }
            case kStatus_Message:
            case kStatus_Upgrade:
                if (m_Interim) {
                    /* "100 Continue", "103 Early Hints" : the response follows */
                    m_Interim = false;
                    continue;
                }

                /*
                    Nothing was asked that what follows could answer : a
                    connection that says more than it was asked isn't
                    kept, its next bytes would be read as the response
                    to the next request
                */
                if (!this->holdEnd(off < len, ERROR_NOERR)) {
                    this->responseEnded(off < len);
                }

                return;
        }
    }
}

void HTTP::disconnected(const char *certificateError, bool broken)
{
    if (m_Held.end) {
        /* Known already, and still to be told */
        m_Held.connectionEnded = true;

        return;
    }

    /*
        A body without length ends with the connection, unless it was lost :
        nothing says that a part of it isn't missing
    */
    if (!broken && this->finish() == kStatus_Message && !m_Interim) {
        if (!this->holdEnd(true, ERROR_NOERR)) {
            this->responseEnded(true);
        }

        return;
    }

    if (certificateError) {
        m_CertificateError = certificateError;

        ndm_logf(NDM_LOG_ERROR, "HTTP", "Invalid certificate for %s : %s",
                 m_Request->getHost(), certificateError);

        this->fail(ERROR_CERTIFICATE);

        return;
    }

    if (m_Reused && !m_ResponseBegan && !m_Retried) {
        /*
            The server closed a connection it had kept, as the request was
            sent on it : it didn't read it. Once, on a new connection.
        */
        m_Retried = true;

        if (!this->startRequest(true)) {
            this->fail(ERROR_SOCKET);
        }

        return;
    }

    if (!this->holdEnd(true, ERROR_DISCONNECTED)) {
        this->fail(ERROR_DISCONNECTED);
    }
}

void HTTP::onHTTPMessageBegin()
{
    m_ResponseBegan = true;
    m_Interim       = false;

    m_Redirect.enabled = false;

    if (m_HTTP.m_Data) {
        m_HTTP.m_Data->used = 0;
    }
}

void HTTP::readContentType()
{
    m_ContentType.clear();
    m_Charset.clear();

    nidium_http_data_type = DATA_NULL;

    const char *header = this->getHeader("content-type");

    if (header == NULL) {
        return;
    }

    const char *end = strchr(header, ';');

    m_ContentType = Trimmed(header, end ? end : header + strlen(header));
    Lower(m_ContentType);

    nidium_http_data_type = DataTypeOf(m_ContentType);

    while (end != NULL) {
        const char *param = end + 1;

        end = strchr(param, ';');

        std::string pair = Trimmed(param, end ? end : param + strlen(param));
        size_t eq        = pair.find('=');

        if (eq == std::string::npos) {
            continue;
        }

        std::string name = pair.substr(0, eq);
        Lower(name);

        if (name != "charset") {
            continue;
        }

        m_Charset = pair.substr(eq + 1);

        if (m_Charset.size() >= 2 && m_Charset.front() == '"'
            && m_Charset.back() == '"') {
            m_Charset = m_Charset.substr(1, m_Charset.size() - 2);
        }

        Lower(m_Charset);
        break;
    }
}

HTTPParser::HeadersAction HTTP::onHTTPHeaders()
{
    uint16_t status = HTTPParser::getStatusCode();

    if (status >= 100 && status < 200 && status != 101) {
        m_Interim = true;

        return kHeaders_Continue;
    }

    /* A response to HEAD has the headers of the content, but not the content */
    HeadersAction action = m_Request->m_Method == HTTPRequest::kHTTPMethod_Head
                               ? kHeaders_NoBody
                               : kHeaders_Continue;

    if (this->getContentLength() > m_MaxBody) {
        m_PendingError = ERROR_RESPONSE;

        return kHeaders_Refuse;
    }

    m_HTTP.m_StatusCode    = status;
    m_HTTP.m_ContentLength = this->getContentLength();

    this->readContentType();

    const char *location, *range;

    if (status == 206 && (range = this->getHeader("content-range")) != NULL) {
        const char *total = strchr(range, '/');

        m_FileSize = 0;

        if (total != NULL) {
            long long size = atoll(total + 1);

            if (size > 0 && size < LLONG_MAX) {
                m_FileSize = size;
            }
        }
    } else if (m_FollowLocation
               && (status == 301 || status == 302 || status == 303
                   || status == 307 || status == 308)
               && (location = this->getHeader("location")) != NULL) {

        m_FileSize = 0;

        if (++m_Redirect.count > m_MaxRedirect) {
            m_PendingError = ERROR_REDIRECTMAX;

            return kHeaders_Refuse;
        }

        /* The delegate isn't told : what it gets is where this leads */
        m_Redirect.enabled = true;
        m_Redirect.to      = location;

        return action;
    } else {
        /*
            What is compressed is decoded, whatever was asked. Not a part of
            it (206), which can't be : it's given as it came.
        */
        if (status != 206) {
            m_Decoder = HTTPDecoder::Create(this->getHeader("content-encoding"));
        }

        if (m_Decoder) {
            m_HTTP.m_ContentLength = 0;
        }

        m_FileSize = m_HTTP.m_ContentLength;
    }

    /* The delegate can stop the request : nothing of it is used after */
    m_Delegate->onHeader();

    return action;
}

bool HTTP::onHTTPBody(const char *data, size_t len)
{
    /* What comes with an interim response or a redirection is for nobody */
    if (m_Interim || m_Redirect.enabled || len == 0) {
        return true;
    }

    if (m_Paused || m_Held.body) {
        /* The end of what the socket gave before it was paused */
        m_Held.data.append(data, len);
        m_Held.body = true;

        return true;
    }

    return this->readBody(data, len);
}

bool HTTP::readBody(const char *data, size_t len)
{
    if (!m_Decoder) {
        return len == 0 || this->deliverBody(data, len);
    }

    uint64_t generation = m_Generation;

    for (;;) {
        const char *out;
        size_t outLen;

        if (!m_Decoder->decode(&data, &len, &out, &outLen)) {
            ndm_logf(NDM_LOG_ERROR, "HTTP", "Corrupt %s body from %s",
                     this->getHeader("content-encoding"), m_Request->getHost());

            m_PendingError = ERROR_RESPONSE;

            return false;
        }

        if (outLen == 0) {
            return true;
        }

        if (!this->deliverBody(out, outLen)) {
            return false;
        }

        if (generation != m_Generation) {
            /* The delegate stopped the request : the decoder is gone */
            return true;
        }

        if (m_Paused) {
            /* Maybe nothing to read anymore, but more to come out of it */
            m_Held.data.assign(data, len);
            m_Held.body = true;

            return true;
        }
    }
}

bool HTTP::deliverBody(const char *data, size_t len)
{
    if (m_HTTP.m_Data == NULL) {
        m_HTTP.m_Data = buffer_new(2048);
    }

    if (static_cast<uint64_t>(m_HTTP.m_Data->used) + len > m_MaxBody) {
        m_PendingError = ERROR_RESPONSE;

        return false;
    }

    buffer_append_data(m_HTTP.m_Data,
                       reinterpret_cast<const unsigned char *>(data), len);

    /* The delegate can empty the buffer, or stop the request */
    m_Delegate->onProgress(m_HTTP.m_Data->used - len, len, &m_HTTP,
                           nidium_http_data_type);

    return true;
}

/*
    The response is complete. The request is over before the delegate is
    told : it can start another one from there.
*/
void HTTP::responseEnded(bool connectionEnded)
{
    this->clearTimeout();

    if (m_Decoder && !m_Decoder->isComplete()) {
        ndm_logf(NDM_LOG_ERROR, "HTTP", "Truncated %s body from %s",
                 this->getHeader("content-encoding"), m_Request->getHost());

        this->fail(ERROR_RESPONSE);

        return;
    }

    const char *connection = m_Request->getHeader("connection");

    bool keepAlive = !connectionEnded && this->shouldKeepAlive()
                     && !this->isUpgrade()
                     && !(connection && strcasecmp(connection, "close") == 0);

    if (!keepAlive) {
        this->dropConnection(false);
    }

    if (m_Redirect.enabled) {
        std::string location = std::move(m_Redirect.to);

        m_Redirect.enabled = false;

        if (!m_Request->redirect(location.c_str(), m_HTTP.m_StatusCode)) {
            ndm_logf(NDM_LOG_ERROR, "HTTP",
                     "Can't follow the redirection to %s", location.c_str());

            this->fail(ERROR_RESPONSE);

            return;
        }

        if (!this->startRequest(false)) {
            this->fail(ERROR_SOCKET);
        }

        return;
    }

    m_Requesting = false;

    uint64_t generation = ++m_Generation;

    m_Delegate->onRequest(&m_HTTP, nidium_http_data_type);

    if (generation == m_Generation) {
        /* No request was started by the delegate : the body isn't needed */
        this->clearResponse();
    }
}

/* The request ends with an error. The delegate can start another one */
void HTTP::fail(HTTPError err)
{
    this->clearTimeout();
    this->dropConnection(true);
    this->reset();
    this->clearHeld();

    m_Requesting = false;

    uint64_t generation = ++m_Generation;

    if (m_Delegate) {
        m_Delegate->onError(err);
    }

    if (generation == m_Generation) {
        /* No request was started by the delegate */
        this->clearResponse();
    }
}

/*
    Give up the request in progress and close the connection (also the one
    kept between two requests). The delegate is only told for a timeout.
*/
void HTTP::stopRequest(bool timeout)
{
    bool requesting = m_Requesting;

    if (requesting && timeout) {
        this->fail(ERROR_TIMEOUT);

        return;
    }

    this->clearTimeout();
    this->dropConnection(true);

    if (!requesting) {
        return;
    }

    /* Called while the response is read : takes effect when llhttp returns */
    this->reset();
    this->clearResponse();

    m_Requesting = false;
    m_Generation++;
}

HTTP::~HTTP()
{
    this->clearTimeout();
    this->dropConnection(true);

    if (m_Request) {
        delete m_Request;
    }

    m_Delegate = NULL;

    this->clearResponse();
}
// }}}

// {{{ HTTPRequest Implementation
static const struct
{
    HTTPRequest::HTTPMethod method;
    const char *name;
} nidium_http_methods[] = { { HTTPRequest::kHTTPMethod_Get, "GET" },
                            { HTTPRequest::kHTTPMethod_Post, "POST" },
                            { HTTPRequest::kHTTPMethod_Head, "HEAD" },
                            { HTTPRequest::kHTTPMethod_Put, "PUT" },
                            { HTTPRequest::kHTTPMethod_Delete, "DELETE" },
                            { HTTPRequest::kHTTPMethod_Patch, "PATCH" },
                            { HTTPRequest::kHTTPMethod_Options, "OPTIONS" } };

bool HTTPRequest::MethodFromName(const char *name, HTTPMethod *method)
{
    for (const auto &entry : nidium_http_methods) {
        if (strcasecmp(entry.name, name) == 0) {
            *method = entry.method;

            return true;
        }
    }

    return false;
}

const char *HTTPRequest::MethodName(HTTPMethod method)
{
    for (const auto &entry : nidium_http_methods) {
        if (entry.method == method) {
            return entry.name;
        }
    }

    return "GET";
}

HTTPRequest::HTTPRequest(const char *url)
    : m_Method(kHTTPMethod_Get), m_Data(NULL), m_DataLen(0), m_Datafree(free)
{
    this->resetURL(url);
    this->setDefaultHeaders();
}

HTTPRequest::~HTTPRequest()
{
    this->clearData();
}

void HTTPRequest::recycle()
{
    m_Headers.clear();

    this->clearData();

    m_Method = kHTTPMethod_Get;

    this->setDefaultHeaders();
}

void HTTPRequest::setData(char *data, size_t len)
{
    if (data != m_Data) {
        this->clearData();
    }

    m_Data    = data;
    m_DataLen = len;
}

void HTTPRequest::clearData()
{
    if (m_Data != NULL && m_Datafree != NULL) {
        m_Datafree(m_Data);
    }

    m_Data    = NULL;
    m_DataLen = 0;
}

/* "content-type" is sent as "Content-Type", as it always was */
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

bool HTTPRequest::setHeader(const char *key, const char *val)
{
    if (!HTTPHeaders::IsValidName(key, strlen(key))
        || !HTTPHeaders::IsValidValue(val, strlen(val))) {
        return false;
    }

    for (auto &header : m_Headers) {
        if (strcasecmp(header.first.c_str(), key) == 0) {
            header.second = val;

            return true;
        }
    }

    m_Headers.emplace_back(HeaderName(key), val);

    return true;
}

void HTTPRequest::removeHeader(const char *key)
{
    for (auto it = m_Headers.begin(); it != m_Headers.end();) {
        if (strcasecmp(it->first.c_str(), key) == 0) {
            it = m_Headers.erase(it);
        } else {
            ++it;
        }
    }
}

const char *HTTPRequest::getHeader(const char *key) const
{
    for (const auto &header : m_Headers) {
        if (strcasecmp(header.first.c_str(), key) == 0) {
            return header.second.c_str();
        }
    }

    return NULL;
}

bool HTTPRequest::resetURL(const char *url)
{
    HTTPURL parsed;

    if (!HTTPURL::Parse(url, HTTPURL::kFamily_HTTP, &parsed)) {
        m_URL   = HTTPURL();
        m_Valid = false;

        return false;
    }

    m_URL   = std::move(parsed);
    m_Valid = true;

    return true;
}

bool HTTPRequest::setPath(const char *path)
{
    HTTPURL resolved;

    if (!m_Valid || !m_URL.resolve(path, HTTPURL::kFamily_HTTP, &resolved)
        || !resolved.sameOrigin(m_URL)) {
        return false;
    }

    m_URL = std::move(resolved);

    return true;
}

bool HTTPRequest::redirect(const char *location, int status)
{
    HTTPURL to;

    if (!m_Valid || !m_URL.resolve(location, HTTPURL::kFamily_HTTP, &to)) {
        return false;
    }

    /*
        The credentials are for the original server only. Going from http to https
        on the same host is fine.
    */
    bool upgraded
        = !m_URL.secure && to.secure && m_URL.port == 80 && to.port == 443;

    if (strcasecmp(m_URL.host.c_str(), to.host.c_str()) != 0
        || (!upgraded
            && (m_URL.port != to.port || m_URL.secure != to.secure))) {

        this->removeHeader("Authorization");
        this->removeHeader("Cookie");
        /* The name the application gave was the one of the server it asked */
        this->removeHeader("Host");
    }

    m_URL = std::move(to);

    /*
        "See Other" is fetched with a GET, and so is what a POST was
        redirected to with a 301 or a 302 (what every browser does). 307
        and 308 keep the method and the body.
    */
    if ((status == 303 && m_Method != kHTTPMethod_Head)
        || ((status == 301 || status == 302) && m_Method == kHTTPMethod_Post)) {

        m_Method = kHTTPMethod_Get;

        this->clearData();
        this->removeHeader("Content-Type");
        this->removeHeader("Content-Length");
    }

    return true;
}

void HTTPRequest::setDefaultHeaders()
{
    this->setHeader("User-Agent",
                    "Mozilla/5.0 (Unknown arch) nidium/" NIDIUM_VERSION_STR
                    " (nidium, like Gecko) nidium/" NIDIUM_VERSION_STR);
    this->setHeader("Accept-Charset", "UTF-8");
    this->setHeader("Accept", "text/html,application/xhtml+xml,application/"
                              "xml;q=0.9,image/webp,*/*;q=0.8");
}

buffer *HTTPRequest::getHeadersData() const
{
    buffer *ret = buffer_new(1024);

    buffer_append_string(ret, MethodName(m_Method));
    buffer_append_char(ret, ' ');
    buffer_append_string(ret, m_URL.path.c_str());
    buffer_append_string_n(ret, CONST_STR_LEN(" HTTP/1.1\r\n"));

    if (this->getHeader("Host") == NULL) {
        std::string authority = m_URL.authority();

        buffer_append_string_n(ret, CONST_STR_LEN("Host: "));
        buffer_append_string_n(ret, authority.c_str(), authority.size());
        buffer_append_string_n(ret, CONST_STR_LEN("\r\n"));
    }

    for (const auto &header : m_Headers) {
        /* The length of the body is what is sent, and it's sent as it is */
        if (strcasecmp(header.first.c_str(), "Content-Length") == 0
            || strcasecmp(header.first.c_str(), "Transfer-Encoding") == 0) {
            continue;
        }

        buffer_append_string_n(ret, header.first.c_str(), header.first.size());
        buffer_append_string_n(ret, ": ", 2);
        buffer_append_string_n(ret, header.second.c_str(),
                               header.second.size());
        buffer_append_string_n(ret, CONST_STR_LEN("\r\n"));
    }

    if (this->getHeader("Accept-Encoding") == NULL) {
        /* A part of what is compressed can't be decoded */
        buffer_append_string_n(ret, CONST_STR_LEN("Accept-Encoding: "));
        buffer_append_string(ret, this->getHeader("Range") == NULL
                                      ? HTTPDecoder::Accepted(m_URL.secure)
                                      : "identity");
        buffer_append_string_n(ret, CONST_STR_LEN("\r\n"));
    }

    if (this->getHeader("Authorization") == NULL
        && (!m_URL.username.empty() || !m_URL.password.empty())) {
        /* The credentials of the URL (http://user:password@host/) */
        std::string credentials = m_URL.username + ":" + m_URL.password;
        char *encoded           = Utils::B64Encode(
            reinterpret_cast<const unsigned char *>(credentials.c_str()),
            credentials.size());

        if (encoded) {
            buffer_append_string_n(ret, CONST_STR_LEN("Authorization: Basic "));
            buffer_append_string(ret, encoded);
            buffer_append_string_n(ret, CONST_STR_LEN("\r\n"));

            free(encoded);
        }
    }

    if (this->hasBody()) {
        char length[32];
        int n = snprintf(length, sizeof(length), "%zu", m_DataLen);

        buffer_append_string_n(ret, CONST_STR_LEN("Content-Length: "));
        buffer_append_string_n(ret, length, n);
        buffer_append_string_n(ret, CONST_STR_LEN("\r\n"));
    } else if (m_Method == kHTTPMethod_Post || m_Method == kHTTPMethod_Put
               || m_Method == kHTTPMethod_Patch) {
        /* Some servers want a length for these, even without a body */
        buffer_append_string_n(ret, CONST_STR_LEN("Content-Length: 0\r\n"));
    }

    buffer_append_string_n(ret, CONST_STR_LEN("\r\n"));

    return ret;
}
// }}}

} // namespace Net
} // namespace Nidium
