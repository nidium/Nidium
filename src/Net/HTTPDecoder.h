/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef net_httpdecoder_h__
#define net_httpdecoder_h__

#include <stddef.h>

#include <memory>

namespace Nidium {
namespace Net {

// {{{ HTTPDecoder
/*
    The content of a body that was compressed (Content-Encoding), as it
    comes : gzip and deflate.
*/
class HTTPDecoder
{
public:
    /* What a request says it accepts */
    static const char *const kAccepted;

    /*
        The most a compressed byte can give (a match of 258 bytes takes two
        bits)
    */
    static const unsigned int kMaxRatio = 1032;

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

    /* The body can end here : it did, or it has nothing at all */
    bool isComplete() const;

private:
    struct State;

    explicit HTTPDecoder(bool gzip);

    std::unique_ptr<State> m_State;
};
// }}}

} // namespace Net
} // namespace Nidium

#endif
