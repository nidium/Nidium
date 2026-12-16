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
#include "Net/HTTPCache.h"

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
    /* The whole body is there : the listener is told */
    void deliver();

    /*
        The response that is kept (HTTPCache) for the URL of the stream : used as it is while it's
        fresh, confirmed by the server once it's not, and what is left when the server can't be
        reached. Only for a stream read from its start.
    */
    bool loadCached(HTTPRequest *req);
    /* Later : who asks for the content doesn't expect it before its function returns */
    void deliverCachedLater();
    void useCached();
    /* An old one is better than nothing, unless the server said it isn't */
    bool canUseCachedOnError() const
    {
        return m_Cached && !m_Cached.m_Info.m_MustRevalidate;
    }
    void clearCacheTimer();
    static int OnCacheTimer(void *arg);

    HTTPCache::Entry m_Cached;
    /* What it's kept under, empty when this stream doesn't use the cache */
    std::string m_CacheKey;
    /* The response being received can be kept, with this */
    bool m_Storable = false;
    HTTPCache::Info m_StorableInfo;
    /* The content comes from m_Cached */
    bool m_FromCache      = false;
    uint64_t m_CacheTimer = 0;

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
