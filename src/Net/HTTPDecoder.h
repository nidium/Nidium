/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef net_httpdecoder_h__
#define net_httpdecoder_h__

#include <stddef.h>
#include <stdint.h>

#include <memory>

namespace Nidium {
namespace Net {

// {{{ HTTPDecoder
/*
    The content of a body that was compressed (Content-Encoding), as it
    comes : gzip, deflate and brotli.
*/
class HTTPDecoder
{
public:
    /*
        What a request says it accepts. Brotli only with TLS, as browsers :
        what is between the two ends of a plain connection can know gzip only
    */
    static const char *Accepted(bool secure);

    /*
        The decoder of a Content-Encoding (can be NULL). None when there is
        nothing to decode, or for an encoding that isn't known : the body
        is then given as it came.
    */
    static std::unique_ptr<HTTPDecoder> Create(const char *encoding);

    ~HTTPDecoder();

    HTTPDecoder(const HTTPDecoder &)            = delete;
    HTTPDecoder &operator=(const HTTPDecoder &) = delete;

    /*
        Reads from |data|, which moves forward, and gives a part of the
        content in |out|, valid until the next call. To call until |outLen|
        is 0 : everything was then read. false when the data is corrupt.
    */
    bool decode(const char **data, size_t *len, const char **out, size_t *outLen);

    /* The most |len| compressed bytes can give : UINT64_MAX when there is no telling */
    uint64_t maxSize(uint64_t len) const;

    /* The body can end here : it did, or it has nothing at all */
    bool isComplete() const;

private:
    struct State;

    enum Format { kFormat_Gzip, kFormat_Deflate, kFormat_Brotli };

    explicit HTTPDecoder(Format format);

    bool inflatePart(const char **data, size_t *len, size_t *outLen);
    bool brotliPart(const char **data, size_t *len, size_t *outLen);

    std::unique_ptr<State> m_State;
};
// }}}

} // namespace Net
} // namespace Nidium

#endif
