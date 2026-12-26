/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Net/HTTPDecoder.h"

#include <limits.h>
#include <string.h>

#include <algorithm>

#include <zlib.h>

#include "Core/Port.h"

namespace Nidium {
namespace Net {

// {{{ HTTPDecoder
const char *const HTTPDecoder::kAccepted = "gzip, deflate";

struct HTTPDecoder::State
{
    z_stream stream;
    bool gzip;
    /* inflateInit2() was called : with the first byte */
    bool started = false;
    bool ended   = false;
    /* What follows the end isn't another part */
    bool ignore = false;
    char out[32 * 1024];
};

std::unique_ptr<HTTPDecoder> HTTPDecoder::Create(const char *encoding)
{
    if (encoding != NULL) {
        if (strcasecmp(encoding, "gzip") == 0 || strcasecmp(encoding, "x-gzip") == 0) {
            return std::unique_ptr<HTTPDecoder>(new HTTPDecoder(true));
        }
        if (strcasecmp(encoding, "deflate") == 0) {
            return std::unique_ptr<HTTPDecoder>(new HTTPDecoder(false));
        }
    }

    return nullptr;
}

HTTPDecoder::HTTPDecoder(bool gzip) : m_State(new State)
{
    memset(&m_State->stream, 0, sizeof(m_State->stream));
    m_State->gzip = gzip;
}

HTTPDecoder::~HTTPDecoder()
{
    if (m_State->started) {
        inflateEnd(&m_State->stream);
    }
}

bool HTTPDecoder::isComplete() const
{
    return !m_State->started || m_State->ended;
}

bool HTTPDecoder::decode(const char **data, size_t *len, const char **out, size_t *outLen)
{
    State *st   = m_State.get();
    z_stream *z = &st->stream;

    *out    = st->out;
    *outLen = 0;

    if (!st->started) {
        if (*len == 0) {
            return true;
        }

        /*
            "deflate" is the format of zlib, but some servers send what is
            inside without its header. The first byte tells : in a header
            its low half is 8, which no compressor starts with.
        */
        int bits = st->gzip ? 16 + MAX_WBITS : ((**data & 0x0F) == 8 ? MAX_WBITS : -MAX_WBITS);

        if (inflateInit2(z, bits) != Z_OK) {
            return false;
        }

        st->started = true;
    }

    for (;;) {
        if (st->ended) {
            if (*len == 0) {
                return true;
            }

            /* A gzip can be several, one after the other. Anything else that follows is ignored, as browsers do */
            if (st->ignore || !st->gzip || static_cast<unsigned char>(**data) != 0x1F) {
                st->ignore = true;
                *data += *len;
                *len = 0;

                return true;
            }

            if (inflateReset(z) != Z_OK) {
                return false;
            }
            st->ended = false;
        }

        uInt given = static_cast<uInt>(std::min<size_t>(*len, UINT_MAX));

        z->next_in   = reinterpret_cast<Bytef *>(const_cast<char *>(*data));
        z->avail_in  = given;
        z->next_out  = reinterpret_cast<Bytef *>(st->out);
        z->avail_out = sizeof(st->out);

        int ret = inflate(z, Z_NO_FLUSH);

        *data += given - z->avail_in;
        *len -= given - z->avail_in;
        *outLen = sizeof(st->out) - z->avail_out;

        if (ret == Z_STREAM_END) {
            st->ended = true;
        } else if (ret != Z_OK && ret != Z_BUF_ERROR) {
            /* Z_BUF_ERROR : it only needs more */
            return false;
        }

        /* Nothing came out of what was read (a header) : go on until there is nothing to read */
        if (*outLen > 0 || (*len == 0 && !st->ended) || ret == Z_BUF_ERROR) {
            return true;
        }
    }
}
// }}}

} // namespace Net
} // namespace Nidium
