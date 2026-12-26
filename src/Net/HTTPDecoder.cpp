/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Net/HTTPDecoder.h"

#include <limits.h>
#include <string.h>

#include <algorithm>

#include <brotli/decode.h>
#include <zlib.h>

#include "Core/Port.h"

namespace Nidium {
namespace Net {

// {{{ HTTPDecoder
struct HTTPDecoder::State
{
    Format format;
    z_stream stream;
    BrotliDecoderState *brotli = NULL;
    /* Something was read */
    bool started = false;
    bool ended   = false;
    /* What follows the end isn't another part */
    bool ignore = false;
    char out[32 * 1024];
};

const char *HTTPDecoder::Accepted(bool secure)
{
    return secure ? "gzip, deflate, br" : "gzip, deflate";
}

std::unique_ptr<HTTPDecoder> HTTPDecoder::Create(const char *encoding)
{
    static const struct
    {
        const char *name;
        Format format;
    } formats[] = { { "gzip", kFormat_Gzip }, { "x-gzip", kFormat_Gzip },
                    { "deflate", kFormat_Deflate }, { "br", kFormat_Brotli } };

    if (encoding != NULL) {
        for (const auto &entry : formats) {
            if (strcasecmp(encoding, entry.name) == 0) {
                return std::unique_ptr<HTTPDecoder>(new HTTPDecoder(entry.format));
            }
        }
    }

    return nullptr;
}

HTTPDecoder::HTTPDecoder(Format format) : m_State(new State)
{
    memset(&m_State->stream, 0, sizeof(m_State->stream));
    m_State->format = format;
}

HTTPDecoder::~HTTPDecoder()
{
    if (m_State->brotli) {
        BrotliDecoderDestroyInstance(m_State->brotli);
    } else if (m_State->started) {
        inflateEnd(&m_State->stream);
    }
}

uint64_t HTTPDecoder::maxSize(uint64_t len) const
{
    /* A match of 258 bytes takes two bits */
    static const uint64_t ratio = 1032;

    if (m_State->format == kFormat_Brotli || len >= UINT64_MAX / ratio) {
        return UINT64_MAX;
    }

    return (len + 1) * ratio;
}

bool HTTPDecoder::isComplete() const
{
    return !m_State->started || m_State->ended;
}

bool HTTPDecoder::decode(const char **data, size_t *len, const char **out, size_t *outLen)
{
    State *st = m_State.get();

    *out    = st->out;
    *outLen = 0;

    if (!st->started && *len == 0) {
        return true;
    }

    /* Until something comes out, or nothing is left to read */
    do {
        if (st->ended) {
            /*
                A gzip can be several, one after the other. Anything else
                that follows is ignored, as browsers do
            */
            if (*len > 0
                && (st->ignore || st->format != kFormat_Gzip
                    || static_cast<unsigned char>(**data) != 0x1F)) {
                st->ignore = true;
                *data += *len;
                *len = 0;
            }
            if (*len == 0) {
                return true;
            }

            if (inflateReset(&st->stream) != Z_OK) {
                return false;
            }
            st->ended = false;
        }

        if (!(st->format == kFormat_Brotli ? this->brotliPart(data, len, outLen)
                                           : this->inflatePart(data, len, outLen))) {
            return false;
        }
    } while (*outLen == 0 && *len > 0);

    return true;
}

bool HTTPDecoder::inflatePart(const char **data, size_t *len, size_t *outLen)
{
    State *st   = m_State.get();
    z_stream *z = &st->stream;

    if (!st->started) {
        /*
            "deflate" is the format of zlib, but some servers send what is
            inside without its header. The first byte tells : in a header
            its low half is 8, which no compressor starts with.
        */
        int bits = st->format == kFormat_Gzip
                       ? 16 + MAX_WBITS
                       : ((**data & 0x0F) == 8 ? MAX_WBITS : -MAX_WBITS);

        if (inflateInit2(z, bits) != Z_OK) {
            return false;
        }

        st->started = true;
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

    st->ended = ret == Z_STREAM_END;

    /* Z_BUF_ERROR : it only needs more */
    return ret == Z_OK || ret == Z_STREAM_END || ret == Z_BUF_ERROR;
}

bool HTTPDecoder::brotliPart(const char **data, size_t *len, size_t *outLen)
{
    State *st = m_State.get();

    if (!st->started) {
        st->brotli = BrotliDecoderCreateInstance(NULL, NULL, NULL);

        if (st->brotli == NULL) {
            return false;
        }

        st->started = true;
    }

    const uint8_t *in = reinterpret_cast<const uint8_t *>(*data);
    uint8_t *out      = reinterpret_cast<uint8_t *>(st->out);
    size_t left       = *len;
    size_t room       = sizeof(st->out);

    BrotliDecoderResult ret
        = BrotliDecoderDecompressStream(st->brotli, &left, &in, &room, &out, NULL);

    *data += *len - left;
    *len    = left;
    *outLen = sizeof(st->out) - room;

    st->ended = ret == BROTLI_DECODER_RESULT_SUCCESS;

    return ret != BROTLI_DECODER_RESULT_ERROR;
}
// }}}

} // namespace Net
} // namespace Nidium
