/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef net_httpstream_h__
#define net_httpstream_h__

#include "Core/Messages.h"
#include "IO/Stream.h"
#include "Net/HTTP.h"

namespace Nidium {
namespace Net {

class HTTPStream : public Nidium::IO::Stream, public HTTPDelegate
{
public:
    explicit HTTPStream(const char *location);
    virtual ~HTTPStream();

    static Nidium::IO::Stream *CreateStream(const char *location)
    {
        return new HTTPStream(location);
    }
    static const char *GetBaseDir()
    {
        return NULL;
    }

    static bool AllowLocalFileStream()
    {
        return false;
    }

    static bool AllowSyncStream()
    {
        return false;
    }

    virtual void stop() override;
    virtual void getContent() override;
    virtual void seek(size_t pos) override;

    virtual size_t getFileSize() const override;
    int getStatusCode() const override;
    virtual bool hasDataAvailable() const override;

    virtual const char *getPath() const override;

    void notifyAvailable();

protected:
    virtual const unsigned char *onGetNextPacket(size_t *len,
                                                 int *err) override;
    virtual void onStart(size_t packets, size_t seek) override;

    /* Everything the server will send (from m_StartPosition) is buffered */
    bool readComplete() const
    {
        return m_Ended || (m_SizeKnown && m_BytesBuffered == m_Mapped.size);
    }

private:
    HTTP *m_Http;

    void onRequest(HTTP::HTTPData *h, HTTP::DataType) override;
    void onProgress(size_t offset,
                    size_t len,
                    HTTP::HTTPData *h,
                    HTTP::DataType) override;
    void onError(HTTP::HTTPError err) override;
    void onHeader() override;
    void releaseBuffer();
    void recycleBuffer();
    void startRequest(HTTPRequest *req);

    /*
        The body, in anonymous memory : its address never changes, a packet
        returned by getNextPacket() can be read by another thread while more
        data is received. |size| is the Content-Length, or an address space
        reserved for a body of unknown size.
    */
    struct
    {
        void *addr;
        size_t size;
    } m_Mapped;

    /* The response has a Content-Length */
    bool m_SizeKnown = false;
    /* The response was fully received */
    bool m_Ended = false;

    size_t m_StartPosition;
    size_t m_BytesBuffered;
    size_t m_LastReadUntil;
};

} // namespace Net
} // namespace Nidium

#endif
