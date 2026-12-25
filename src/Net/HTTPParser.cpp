/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Net/HTTPParser.h"
#include "Core/Port.h"

#include <string.h>

namespace Nidium {
namespace Net {

// {{{ HTTPHeaders
const char *HTTPHeaders::get(const char *name) const
{
    for (const Field &field : m_Fields) {
        if (strcasecmp(field.name.c_str(), name) == 0) {
            return field.value.c_str();
        }
    }

    return nullptr;
}

void HTTPHeaders::add(std::string &&name, std::string &&value)
{
    for (Field &field : m_Fields) {
        if (field.name == name) {
            field.value += ", ";
            field.value += value;

            return;
        }
    }

    m_Fields.push_back({ std::move(name), std::move(value) });
}

void HTTPHeaders::clear()
{
    m_Fields.clear();
}

bool HTTPHeaders::IsValidName(const char *name, size_t len)
{
    if (len == 0) {
        return false;
    }

    for (size_t i = 0; i < len; i++) {
        unsigned char c = name[i];

        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z')
            || (c >= 'A' && c <= 'Z')) {
            continue;
        }

        /* The other characters of a token (RFC 9110, 5.6.2) */
        if (c == '\0' || strchr("!#$%&'*+-.^_`|~", c) == nullptr) {
            return false;
        }
    }

    return true;
}

bool HTTPHeaders::IsValidValue(const char *value, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        unsigned char c = value[i];

        if ((c < 0x20 && c != '\t') || c == 0x7f) {
            return false;
        }
    }

    return true;
}
// }}}

// {{{ llhttp callbacks
const llhttp_settings_t *HTTPParser::Settings()
{
    static llhttp_settings_t settings;
    static bool ready = false;

    if (!ready) {
        llhttp_settings_init(&settings);

        settings.on_message_begin         = OnMessageBegin;
        settings.on_url                   = OnURL;
        settings.on_status                = OnStatus;
        settings.on_header_field          = OnHeaderField;
        settings.on_header_value          = OnHeaderValue;
        settings.on_header_value_complete = OnHeaderValueComplete;
        settings.on_headers_complete      = OnHeadersComplete;
        settings.on_body                  = OnBody;
        settings.on_message_complete      = OnMessageComplete;

        ready = true;
    }

    return &settings;
}

int HTTPParser::OnMessageBegin(llhttp_t *p)
{
    HTTPParser *self = From(p);

    self->clearMessage();
    self->m_InMessage = true;

    self->onHTTPMessageBegin();

    return self->m_Aborted ? -1 : 0;
}

bool HTTPParser::countHeaderBytes(size_t len)
{
    m_HeadersSize += len;

    if (m_HeadersSize > m_MaxHeadersSize) {
        m_Error       = kError_HeadersTooLarge;
        m_ErrorReason = "Headers too large";

        return false;
    }

    return true;
}

int HTTPParser::OnURL(llhttp_t *p, const char *at, size_t len)
{
    HTTPParser *self = From(p);

    if (!self->countHeaderBytes(len)) {
        return -1;
    }

    self->m_URL.append(at, len);

    return 0;
}

int HTTPParser::OnStatus(llhttp_t *p, const char *at, size_t len)
{
    HTTPParser *self = From(p);

    if (!self->countHeaderBytes(len)) {
        return -1;
    }

    /* The reason of a status ("Not Found") : the statusText of fetch() */
    self->m_StatusText.append(at, len);

    return 0;
}

int HTTPParser::OnHeaderField(llhttp_t *p, const char *at, size_t len)
{
    HTTPParser *self = From(p);

    if (!self->countHeaderBytes(len)) {
        return -1;
    }

    size_t start = self->m_FieldName.size();

    self->m_FieldName.append(at, len);

    for (size_t i = start; i < self->m_FieldName.size(); i++) {
        char c = self->m_FieldName[i];

        if (c >= 'A' && c <= 'Z') {
            self->m_FieldName[i] = c + ('a' - 'A');
        }
    }

    return 0;
}

int HTTPParser::OnHeaderValue(llhttp_t *p, const char *at, size_t len)
{
    HTTPParser *self = From(p);

    if (!self->countHeaderBytes(len)) {
        return -1;
    }

    self->m_FieldValue.append(at, len);

    return 0;
}

int HTTPParser::OnHeaderValueComplete(llhttp_t *p)
{
    HTTPParser *self = From(p);

    /*
        The trailers of a chunked body come here too, after the body. They
        aren't headers : merged with them, what a client adds after its
        body would be read as a header its proxy set or removed (RFC 9110,
        6.5.1). Nothing here uses them : they are read and dropped.
    */
    if (!self->m_HeadersDone) {
        /*
            Looking for a name is a walk through the ones before : the
            number of headers is limited as their size is, and each one
            counts for its line (": " and the line feed), so that
            thousands of empty headers aren't free.
        */
        if (self->m_Headers.fields().size() >= kMaxHeadersCount
            || !self->countHeaderBytes(4)) {
            self->m_Error       = kError_HeadersTooLarge;
            self->m_ErrorReason = "Headers too large";

            return -1;
        }

        self->m_Headers.add(std::move(self->m_FieldName),
                            std::move(self->m_FieldValue));
    }

    self->m_FieldName.clear();
    self->m_FieldValue.clear();

    return 0;
}

int HTTPParser::OnHeadersComplete(llhttp_t *p)
{
    HTTPParser *self = From(p);

    self->m_HeadersDone      = true;
    self->m_StatusCode       = p->status_code;
    self->m_Method           = p->method;
    self->m_HTTPMajor        = p->http_major;
    self->m_HTTPMinor        = p->http_minor;
    self->m_HasContentLength = (p->flags & F_CONTENT_LENGTH) != 0;
    self->m_ContentLength    = self->m_HasContentLength ? p->content_length : 0;
    self->m_Chunked          = (p->flags & F_CHUNKED) != 0;
    self->m_Upgrade          = p->upgrade != 0;
    self->m_KeepAlive        = llhttp_should_keep_alive(p) != 0;

    if (self->m_ContentLength > self->m_MaxBodySize) {
        self->m_Error       = kError_BodyTooLarge;
        self->m_ErrorReason = "Body too large";

        return -1;
    }

    HeadersAction action = self->onHTTPHeaders();

    if (self->m_Aborted) {
        return -1;
    }

    switch (action) {
        case kHeaders_NoBody:
            /* llhttp then goes to the end of the message */
            return 1;
        case kHeaders_Refuse:
            self->m_Error       = kError_Refused;
            self->m_ErrorReason = "Message refused";
            return -1;
        default:
            return 0;
    }
}

int HTTPParser::OnBody(llhttp_t *p, const char *at, size_t len)
{
    HTTPParser *self = From(p);

    if (self->m_Aborted) {
        return -1;
    }

    self->m_BodySize += len;

    if (self->m_BodySize > self->m_MaxBodySize) {
        self->m_Error       = kError_BodyTooLarge;
        self->m_ErrorReason = "Body too large";

        return -1;
    }

    if (!self->onHTTPBody(at, len)) {
        if (!self->m_Aborted) {
            self->m_Error       = kError_Refused;
            self->m_ErrorReason = "Body refused";
        }

        return -1;
    }

    return self->m_Aborted ? -1 : 0;
}

int HTTPParser::OnMessageComplete(llhttp_t *p)
{
    HTTPParser *self = From(p);

    self->m_Complete  = true;
    self->m_InMessage = false;
    /*
        Again : a message whose body was skipped doesn't end with the
        connection. llhttp forgets the flags of the message after this.
    */
    self->m_KeepAlive = llhttp_should_keep_alive(p) != 0;

    /*
        Stop here : parse() returns, and what the message leads to happens
        out of llhttp. finish() is the end anyway.
    */
    return self->m_Finishing ? 0 : HPE_PAUSED;
}
// }}}

// {{{ Implementation
HTTPParser::HTTPParser(Type type) : m_Type(type)
{
    llhttp_init(&m_Parser, type == kType_Request ? HTTP_REQUEST : HTTP_RESPONSE,
                Settings());

    m_Parser.data = this;
}

HTTPParser::~HTTPParser()
{
}

void HTTPParser::clearMessage()
{
    m_Headers.clear();
    m_FieldName.clear();
    m_FieldValue.clear();
    m_URL.clear();
    m_StatusText.clear();

    m_HeadersSize      = 0;
    m_StatusCode       = 0;
    m_Method           = 0;
    m_HTTPMajor        = 0;
    m_HTTPMinor        = 0;
    m_HasContentLength = false;
    m_Chunked          = false;
    m_KeepAlive        = false;
    m_Upgrade          = false;
    m_HeadersDone      = false;
    m_ContentLength    = 0;
    m_BodySize         = 0;
}

HTTPParser::Status HTTPParser::fail(Error error, const char *reason)
{
    if (m_Error == kError_None) {
        m_Error       = error;
        m_ErrorReason = reason ? reason : "";
    }

    m_InMessage = false;

    return kStatus_Error;
}

void HTTPParser::reset()
{
    if (m_Parsing) {
        /* llhttp is running : its callbacks stop it, parse() resets */
        m_Aborted = true;

        return;
    }

    llhttp_reset(&m_Parser);

    this->clearMessage();

    m_Error = kError_None;
    m_ErrorReason.clear();

    m_Aborted   = false;
    m_Complete  = false;
    m_InMessage = false;
}

const char *HTTPParser::getMethod() const
{
    return llhttp_method_name(static_cast<llhttp_method_t>(m_Method));
}

HTTPParser::Status HTTPParser::parse(const char *data, size_t len, size_t *used)
{
    size_t unused;

    if (used == nullptr) {
        used = &unused;
    }

    *used = len;

    if (m_Parsing || m_Error != kError_None) {
        return kStatus_Error;
    }

    m_Parsing  = true;
    m_Aborted  = false;
    m_Complete = false;

    size_t off    = 0;
    Status status = kStatus_NeedMore;

    for (;;) {
        llhttp_errno_t err = llhttp_execute(&m_Parser, data + off, len - off);

        if (m_Aborted) {
            status = kStatus_Aborted;
            break;
        }

        if (err == HPE_OK) {
            off = len;
            break;
        }

        const char *pos = llhttp_get_error_pos(&m_Parser);

        if (err == HPE_PAUSED) {
            /* The end of a message : OnMessageComplete() */
            off = pos ? pos - data : len;

            llhttp_resume(&m_Parser);

            status = m_Upgrade ? kStatus_Upgrade : kStatus_Message;
            break;
        }

        if (err == HPE_PAUSED_UPGRADE) {
            /*
                llhttp stops after a message that asks for another protocol.
                The caller was told (kStatus_Upgrade) and calls again : it
                declined, what follows is HTTP.
            */
            off = pos ? pos - data : len;

            llhttp_resume_after_upgrade(&m_Parser);

            if (off >= len) {
                off = len;
                break;
            }

            continue;
        }

        m_Parsing = false;

        const char *reason = llhttp_get_error_reason(&m_Parser);

        return this->fail(kError_Syntax,
                          reason ? reason : llhttp_errno_name(err));
    }

    m_Parsing = false;

    if (status == kStatus_Aborted) {
        this->reset();

        return kStatus_Aborted;
    }

    *used = off;

    return status;
}

HTTPParser::Status HTTPParser::finish()
{
    if (m_Parsing || m_Error != kError_None) {
        return kStatus_Error;
    }

    m_Parsing   = true;
    m_Finishing = true;
    m_Complete  = false;

    llhttp_errno_t err = llhttp_finish(&m_Parser);

    m_Finishing = false;
    m_Parsing   = false;

    if (err != HPE_OK) {
        return this->fail(kError_Truncated, "Connection closed in a message");
    }

    return m_Complete ? kStatus_Message : kStatus_NeedMore;
}
// }}}

} // namespace Net
} // namespace Nidium
