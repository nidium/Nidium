/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Net/HTTPStream.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>

#include "Binding/NidiumJS.h"

using Nidium::IO::Stream;

namespace Nidium {
namespace Net {

// {{{ Preamble

/*
    Address space reserved for a body without Content-Length. Only what is
    received uses memory. What comes after is dropped, unless the stream is
    read by packets : the data already read is then discarded.
*/
#define SIZE_FOR_UNKNOWN_CONTENT_LENGTH (1024LL * 1024LL * 1024LL)
#define RECYCLE_AFTER_BYTES_READ (1024LL * 1024LL * 16LL)

#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0
#endif

// }}}

// {{{ Implementation
HTTPStream::HTTPStream(const char *location)
    : Stream(location), m_StartPosition(0), m_BytesBuffered(0),
      m_LastReadUntil(0)
{

    m_Mapped.addr = NULL;
    m_Mapped.size = 0;

    m_Http = new HTTP(Binding::NidiumJS::GetNet());
}

void HTTPStream::stop()
{
    m_Http->stopRequest();
}

void HTTPStream::getContent()
{
    this->onStart(0, 0);
    m_NeedToSendUpdate = false;
}

size_t HTTPStream::getFileSize() const
{
    return m_Http->getFileSize();
}

int HTTPStream::getStatusCode() const
{
    return m_Http->getStatusCode();
}

int Nidium_HTTPStream_notifyAvailable(void *arg)
{
    HTTPStream *http = static_cast<HTTPStream *>(arg);

    http->notifyAvailable();
    return 0;
}

void HTTPStream::seek(size_t pos)
{
    size_t max = m_StartPosition + m_BytesBuffered;

    /*
        We can read directly from our buffer
    */
    if (pos >= m_StartPosition && pos < max
        && (pos <= max - m_PacketsSize || this->readComplete())) {

        ape_global *ape    = Binding::NidiumJS::GetNet();
        m_LastReadUntil    = pos - m_StartPosition;
        m_PendingSeek      = true;
        m_NeedToSendUpdate = false;

        timer_dispatch_async(Nidium_HTTPStream_notifyAvailable, this);

        return;
    }

    /*
        We need to seek in HTTP
    */
    HTTPRequest *req = m_Http->getRequest();

    m_Http->stopRequest();

    m_PendingSeek = true;
    char seekstr[64];
    snprintf(seekstr, sizeof(seekstr), "bytes=%zu-", pos);

    if (req) {
        req->recycle();
    } else {
        req = new HTTPRequest(m_Location);
    }

    req->setHeader("Range", seekstr);

    m_StartPosition = pos;
    m_LastReadUntil = 0;
    m_BytesBuffered = 0;

    m_NeedToSendUpdate = true;

    this->startRequest(req);
}

/*
    The listener is told when the request can't even be started : nothing
    else would ever answer it. Later, with a message : it's still in the
    function that asked for the content, and expects nothing before it
    returns (Assets counts what it waits for as it asks).
*/
void HTTPStream::startRequest(HTTPRequest *req)
{
    if (m_Http->request(req, this)) {
        return;
    }

    if (m_Http->getRequest() != req) {
        delete req;
    }

    this->releaseBuffer();

    this->error(m_PendingSeek ? Stream::kErrors_Seek : Stream::kErrors_Open,
                -1);

    m_PendingSeek = false;
}

void HTTPStream::notifyAvailable()
{
    m_PendingSeek      = false;
    m_NeedToSendUpdate = false;

    CREATE_MESSAGE(message_available, Stream::kEvents_AvailableData);
    message_available->m_Args[0].set(m_BytesBuffered - m_LastReadUntil);

    this->notifySync(message_available);
}


HTTPStream::~HTTPStream()
{
    this->releaseBuffer();

    delete m_Http;
}

const char *HTTPStream::getPath() const
{
    if (!m_Http) {
        return NULL;
    }

    return m_Http->getPath();
}

bool HTTPStream::hasDataAvailable() const
{
    /*
        Returns true if we have either enough data buffered or
        if the stream reached the end of file
    */
    return !m_PendingSeek
           && ((m_BytesBuffered - m_LastReadUntil >= m_PacketsSize
                || (m_LastReadUntil != m_BytesBuffered
                    && this->readComplete())));
}

void HTTPStream::releaseBuffer()
{
    if (m_Mapped.addr) {
        munmap(m_Mapped.addr, m_Mapped.size);
        m_Mapped.addr = NULL;
        m_Mapped.size = 0;
    }
}

/*
    Endless stream (a radio) read by packets : drop what was already read,
    so the buffer never fills up. Called when the reader asks for a packet,
    it doesn't use the previous one anymore.
*/
void HTTPStream::recycleBuffer()
{
    if (m_SizeKnown || m_PacketsSize == 0
        || m_LastReadUntil < RECYCLE_AFTER_BYTES_READ) {
        return;
    }

    unsigned char *data = static_cast<unsigned char *>(m_Mapped.addr);

    memmove(data, data + m_LastReadUntil, m_BytesBuffered - m_LastReadUntil);

    m_StartPosition += m_LastReadUntil;
    m_BytesBuffered -= m_LastReadUntil;
    m_LastReadUntil = 0;
}

// }}}

// {{{ Events

void HTTPStream::onStart(size_t packets, size_t seek)
{
    m_StartPosition = seek;
    m_BytesBuffered = 0;
    m_Ended         = false;

    /* From the beginning : what was being read is given up */
    m_Http->stopRequest();

    HTTPRequest *req = m_Http->getRequest();
    if (!req) {
        req = new HTTPRequest(m_Location);
    }

    this->startRequest(req);
}

const unsigned char *HTTPStream::onGetNextPacket(size_t *len, int *err)
{
    unsigned char *data;

    if (!m_Mapped.addr) {
        *err = Stream::kDataStatus_Error;
        return NULL;
    }

    if (this->readComplete() && m_LastReadUntil == m_BytesBuffered) {
        *err = Stream::kDataStatus_End;
        return NULL;
    }
    if (!this->hasDataAvailable()) {
        m_NeedToSendUpdate = true;
        *err               = Stream::kDataStatus_Again;
        return NULL;
    }

    this->recycleBuffer();

    /* A whole packet, or what is left at the end */
    size_t byteLeft = m_BytesBuffered - m_LastReadUntil;
    *len            = nidium_min(m_PacketsSize, byteLeft);

    // TODO: new style cast
    data = (unsigned char *)(m_Mapped.addr) + m_LastReadUntil;
    m_LastReadUntil += *len;

    return data;
}

void HTTPStream::onRequest(HTTP::HTTPData *h, HTTP::DataType)
{
    this->m_DataBuffer.ended = true;

    /* Now the size is known, even without Content-Length */
    m_Ended = true;

    buffer buf;
    buffer_init(&buf);

    buf.data = static_cast<unsigned char *>(m_Mapped.addr);
    buf.size = buf.used = m_BytesBuffered;

    CREATE_MESSAGE(message, Stream::kEvents_ReadBuffer);
    message->m_Args[0].set(&buf);

    this->notifySync(message);

    /* A reader waiting for a whole packet gets the last, shorter, one */
    if (m_NeedToSendUpdate && this->hasDataAvailable()) {
        this->notifyAvailable();
    }
}

void HTTPStream::onProgress(size_t offset,
                            size_t len,
                            HTTP::HTTPData *h,
                            HTTP::DataType)
{
    /* overflow or invalid state */
    if (!m_Mapped.addr || m_BytesBuffered + len > m_Mapped.size) {
        m_Http->resetData();
        return;
    }

    // TODO: new style cast
    memcpy((char *)(m_Mapped.addr) + m_BytesBuffered, &h->m_Data->data[offset],
           len);

    m_BytesBuffered += len;

    /* Reset the data buffer, so that data doesn't grow in memory */
    m_Http->resetData();

    CREATE_MESSAGE(msg_progress, Stream::kEvents_Progress);
    msg_progress->m_Args[0].set(m_Http->getFileSize());
    msg_progress->m_Args[1].set(m_StartPosition);
    msg_progress->m_Args[2].set(m_BytesBuffered);
    msg_progress->m_Args[3].set(m_LastReadUntil);

    this->notifySync(msg_progress);

    if (m_NeedToSendUpdate && this->hasDataAvailable()) {
        this->notifyAvailable();
    }
}

void HTTPStream::onError(HTTP::HTTPError err)
{
    this->releaseBuffer();

    if (m_PendingSeek) {
        this->errorSync(Stream::kErrors_Seek, -1);
        m_PendingSeek = false;
        this->stop();
        return;
    }
    switch (err) {
        case HTTP::ERROR_HTTPCODE:
            this->errorSync(Stream::kErrors_Open, m_Http->getStatusCode());
            break;
        default:
            /*
                Every other failure, a refused connection or an invalid
                certificate included : the listener would wait for ever
            */
            this->errorSync(Stream::kErrors_Open, -1);
            break;
    }
}

void HTTPStream::onHeader()
{
    m_BytesBuffered = 0;
    m_Ended         = false;

    this->releaseBuffer();
    /*
        HTTP didn't returned a partial content (HTTP 206) (seek failed?)
    */
    if (m_PendingSeek && m_Http->getStatusCode() != 206) {
        this->errorSync(Stream::kErrors_Seek, -1);

        m_PendingSeek = false;
        this->stop();
        return;
    }

    m_PendingSeek = false;

    m_SizeKnown   = m_Http->m_HTTP.m_ContentLength != 0;
    m_Mapped.size = (m_SizeKnown ? m_Http->m_HTTP.m_ContentLength
                                 : SIZE_FOR_UNKNOWN_CONTENT_LENGTH);

    m_Mapped.addr = mmap(NULL, m_Mapped.size, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);

    if (m_Mapped.addr == MAP_FAILED) {
        m_Mapped.addr = NULL;
        m_Mapped.size = 0;
        this->stop();

        return;
    }
}

// }}}

} // namespace Net
} // namespace Nidium
