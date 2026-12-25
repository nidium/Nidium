/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef net_httpcache_h__
#define net_httpcache_h__

#include <stddef.h>
#include <stdint.h>

#include <functional>
#include <string>

namespace Nidium {
namespace Net {

/*
    The responses that can be used again, kept in the cache directory of the
    user : what is loaded by its URL (HTTPStream : an image, a font, a
    module...) isn't asked again as long as the server said it's good, and is
    confirmed by the server afterwards. The rules are the ones of RFC 9111
    for a private cache.

    There is a file for each URL : the body, so that it's mapped as it is,
    then what is known of it, and a checksum. A file is written under another
    name then renamed : two processes can share the directory without a lock,
    and one that was cut short (a power cut) isn't used.

    Off until Enable() is called, which the frontend does.
*/
class HTTPCache
{
public:
    /* What the response said of itself */
    struct Info
    {
        std::string m_ETag;
        std::string m_LastModified;
        /* When it was received, in seconds since 1970 */
        int64_t m_Date = 0;
        /* How long it's good from there, in seconds */
        int64_t m_MaxAge = 0;
        /* Once old it can't be used without asking, even when the server doesn't answer */
        bool m_MustRevalidate = false;

        bool isFresh(int64_t now) const;
        /* The server can say whether it's still good */
        bool canRevalidate() const
        {
            return !m_ETag.empty() || !m_LastModified.empty();
        }
    };

    /* One that is kept. The body is mapped, and unmapped with it */
    class Entry
    {
    public:
        Entry() = default;
        ~Entry();
        Entry(const Entry &) = delete;
        Entry &operator=(const Entry &) = delete;

        explicit operator bool() const
        {
            return m_Data != nullptr;
        }
        /* The memory belongs to the caller (Core::Pages::Free()) */
        void *release();
        void reset();

        Info m_Info;
        void *m_Data  = nullptr;
        size_t m_Size = 0;
    };

    /* A header of the response by its name in lower case, or NULL */
    typedef std::function<const char *(const char *)> Headers;

    /* |directory| ends with a slash, and is created. NIDIUM_HTTP_CACHE=0 in the environment : it stays off */
    static void Enable(const std::string &directory);
    static bool IsEnabled();

    /* Whether a response to a GET without credentials can be kept, and for how long */
    static bool Evaluate(int status, const Headers &headers, int64_t now, Info *out);

    static bool Load(const std::string &url, Entry *out);
    static void Store(const std::string &url, const Info &info, const void *data, size_t size);
    /*
        A response that wasn't modified : |info| gets what its headers say now. False when they
        say it isn't to keep anymore : it's removed, and must not be stored again.
    */
    static bool Renew(const std::string &url,
                      const Headers &headers,
                      int64_t now,
                      Info *info);
    static void Remove(const std::string &url);

    /* "Wed, 16 Dec 2026 14:29:09 GMT", -1 for anything else */
    static int64_t ParseDate(const char *date);
    static int64_t Now();

    /* Removes the files that were used the longest ago, until there are less than |size| bytes */
    static void Prune(uint64_t size);
};

} // namespace Net
} // namespace Nidium

#endif
