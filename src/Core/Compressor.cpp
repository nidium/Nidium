/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Compressor.h"

#include <limits.h>
#include <string.h>

#include <algorithm>

#include <brotli/decode.h>
#include <zlib.h>

namespace Nidium {
namespace Core {

// {{{ Compressor
struct Compressor::State
{
    z_stream stream;
    BrotliDecoderState *brotli = nullptr;
    /* The dictionary was given, or there is none to give */
    bool hasDictionary = false;
    /* kMode_Unzip : the first byte is the one of a gzip */
    bool gzip = false;
    bool read = false;
};

/* The first room for what comes out, then twice as much each time */
static const size_t kFirstRoom = 16 * 1024;

static const char *ErrorName(int error)
{
    switch (error) {
        case Z_NEED_DICT: return "Z_NEED_DICT";
        case Z_ERRNO: return "Z_ERRNO";
        case Z_STREAM_ERROR: return "Z_STREAM_ERROR";
        case Z_DATA_ERROR: return "Z_DATA_ERROR";
        case Z_MEM_ERROR: return "Z_MEM_ERROR";
        case Z_BUF_ERROR: return "Z_BUF_ERROR";
        case Z_VERSION_ERROR: return "Z_VERSION_ERROR";
        default: return "Z_OK";
    }
}

static bool Compresses(Compressor::Mode mode)
{
    return mode == Compressor::kMode_Deflate || mode == Compressor::kMode_Gzip
           || mode == Compressor::kMode_DeflateRaw;
}

Compressor::Compressor(Options &&options) : m_Options(std::move(options)), m_State(new State)
{
}

Compressor::~Compressor()
{
    this->stop();
}

void Compressor::stop()
{
    if (!m_Started) {
        return;
    }

    if (m_Options.mode == kMode_BrotliDecode) {
        BrotliDecoderDestroyInstance(m_State->brotli);
        m_State->brotli = nullptr;
    } else if (Compresses(m_Options.mode)) {
        deflateEnd(&m_State->stream);
    } else {
        inflateEnd(&m_State->stream);
    }

    m_Started = false;
}

bool Compressor::fail(int error, const char *message)
{
    m_Error     = error;
    m_ErrorCode = ErrorName(error);
    /* What zlib says is more precise */
    m_ErrorMessage = m_Options.mode != kMode_BrotliDecode && m_Started && m_State->stream.msg ? m_State->stream.msg
                                                                                              : message;

    return false;
}

/* Only made when something is given : an application can have many streams that wait */
bool Compressor::start()
{
    if (m_Started) {
        return true;
    }

    const std::vector<uint8_t> &dictionary = m_Options.dictionary;
    State *st                              = m_State.get();
    int bits = m_Options.windowBits, ret = Z_OK;

    if (m_Options.mode == kMode_BrotliDecode) {
        st->brotli = BrotliDecoderCreateInstance(nullptr, nullptr, nullptr);

        if (!st->brotli) {
            return this->fail(Z_MEM_ERROR, "Initialization failed");
        }

        m_Started = true;

        for (const auto &param : m_Options.params) {
            if (!BrotliDecoderSetParameter(st->brotli, static_cast<BrotliDecoderParameter>(param.first),
                                           param.second)) {
                return this->fail(Z_STREAM_ERROR, "Initialization failed");
            }
        }

        return true;
    }

    memset(&st->stream, 0, sizeof(st->stream));

    switch (m_Options.mode) {
        case kMode_Gzip:
        case kMode_Gunzip: bits += 16; break;
        case kMode_Unzip: bits += 32; break;
        /* (zlib refuses 8 there) */
        case kMode_DeflateRaw: bits = -std::max(bits, 9); break;
        case kMode_InflateRaw: bits = -bits; break;
        default: break;
    }

    ret = Compresses(m_Options.mode) ? deflateInit2(&st->stream, m_Options.level, Z_DEFLATED, bits, m_Options.memLevel,
                                                    m_Options.strategy)
                                     : inflateInit2(&st->stream, bits);

    if (ret != Z_OK) {
        return this->fail(ret, "Init error");
    }

    m_Started         = true;
    st->hasDictionary = dictionary.empty();

    /* The others ask for it (Z_NEED_DICT), and a gzip has none */
    if (!st->hasDictionary) {
        const uInt size = static_cast<uInt>(dictionary.size());

        if (m_Options.mode == kMode_Deflate || m_Options.mode == kMode_DeflateRaw) {
            ret = deflateSetDictionary(&st->stream, dictionary.data(), size);
        } else if (m_Options.mode == kMode_InflateRaw) {
            ret = inflateSetDictionary(&st->stream, dictionary.data(), size);
        }

        if (ret != Z_OK) {
            return this->fail(ret, "Failed to set dictionary");
        }
    }

    return true;
}

void Compressor::reset()
{
    this->stop();

    m_Ended        = false;
    m_Error        = 0;
    m_State->read  = false;
    m_State->gzip  = false;
}

bool Compressor::setParams(int level, int strategy)
{
    m_Options.level    = level;
    m_Options.strategy = strategy;

    if (!m_Started || !Compresses(m_Options.mode)) {
        return true;
    }

    /* What waited was flushed : there is nothing to write, but zlib refuses to have no room for it */
    uint8_t room[64];
    z_stream *z = &m_State->stream;

    z->next_in   = room;
    z->avail_in  = 0;
    z->next_out  = room;
    z->avail_out = sizeof(room);

    int ret = deflateParams(z, level, strategy);

    if ((ret != Z_OK && ret != Z_BUF_ERROR) || z->avail_out != sizeof(room)) {
        return this->fail(ret == Z_OK ? Z_STREAM_ERROR : ret, "Failed to set parameters");
    }

    return true;
}

bool Compressor::run(const uint8_t *data, size_t *len, int flush, size_t limit, std::vector<uint8_t> *out)
{
    if (!this->start()) {
        return false;
    }

    return m_Options.mode == kMode_BrotliDecode ? this->runBrotli(data, len, flush, limit, out)
                                                : this->runZlib(data, len, flush, limit, out);
}

bool Compressor::runZlib(const uint8_t *data, size_t *len, int flush, size_t limit, std::vector<uint8_t> *out)
{
    static uint8_t nothing = 0;

    State *st           = m_State.get();
    z_stream *z         = &st->stream;
    const bool compress = Compresses(m_Options.mode);
    const auto step     = [&](int how) { return compress ? deflate(z, how) : inflate(z, how); };
    size_t size         = 0;
    size_t room         = std::min(limit, kFirstRoom);

    if (!st->read && *len > 0) {
        st->read = true;
        st->gzip = m_Options.mode == kMode_Gunzip || (m_Options.mode == kMode_Unzip && data[0] == 0x1F);
    }

    if (compress && flush == Z_FINISH) {
        /* It most often fits, whole */
        room = std::min<size_t>(limit, deflateBound(z, static_cast<uLong>(std::min<size_t>(*len, ULONG_MAX / 2))));
    }

    for (;;) {
        /* The sizes of zlib have 32 bits : a big one is given in several times */
        const uInt given = static_cast<uInt>(std::min<size_t>(*len, UINT_MAX));
        const int how    = given == *len ? flush : Z_NO_FLUSH;

        out->resize(room);

        const uInt space = static_cast<uInt>(std::min<size_t>(room - size, UINT_MAX));

        z->next_in   = const_cast<Bytef *>(data ? data : &nothing);
        z->avail_in  = given;
        z->next_out  = out->data() + size;
        z->avail_out = space;

        int ret = step(how);

        if (ret == Z_NEED_DICT && !m_Options.dictionary.empty() && !st->hasDictionary) {
            ret = inflateSetDictionary(z, m_Options.dictionary.data(), static_cast<uInt>(m_Options.dictionary.size()));

            if (ret == Z_OK) {
                st->hasDictionary = true;
                ret               = step(how);
            } else if (ret == Z_DATA_ERROR) {
                /* Not the one it was made with */
                ret = Z_NEED_DICT;
            }
        }

        /* A gzip can be several, one after the other. Zeros that follow are ignored */
        while (ret == Z_STREAM_END && st->gzip && m_Options.several && z->avail_in > 0 && z->next_in[0] != 0) {
            inflateReset(z);
            ret = step(how);
        }

        const size_t used = given - z->avail_in;

        data = data ? data + used : data;
        *len -= used;
        size += space - z->avail_out;

        const bool full = z->avail_out == 0;

        m_Ended = ret == Z_STREAM_END;

        if (ret == Z_NEED_DICT) {
            out->clear();
            return this->fail(ret, m_Options.dictionary.empty() ? "Missing dictionary" : "Bad dictionary");
        }
        if (ret != Z_OK && ret != Z_STREAM_END && ret != Z_BUF_ERROR) {
            out->clear();
            return this->fail(ret, "Zlib error");
        }

        if (!full || m_Ended) {
            if (*len > 0 && !m_Ended && used > 0) {
                continue;
            }
            /* All was read, and it isn't the end */
            if (ret == Z_BUF_ERROR && flush == Z_FINISH) {
                out->clear();
                return this->fail(Z_BUF_ERROR, "unexpected end of file");
            }
            break;
        }
        if (size == limit) {
            break;
        }

        if (size == room) {
            room = room > limit / 2 ? limit : room * 2;
        }
    }

    out->resize(size);

    return true;
}

bool Compressor::runBrotli(const uint8_t *data, size_t *len, int flush, size_t limit, std::vector<uint8_t> *out)
{
    /* BROTLI_OPERATION_FINISH, of the encoder */
    static const int kFinish = 2;

    BrotliDecoderState *brotli = m_State->brotli;
    size_t size                = 0;
    size_t room                = std::min(limit, kFirstRoom);

    if (m_Ended) {
        return true;
    }

    for (;;) {
        out->resize(room);

        uint8_t *next = out->data() + size;
        size_t left   = room - size;

        BrotliDecoderResult ret = BrotliDecoderDecompressStream(brotli, len, &data, &left, &next, nullptr);

        size = room - left;

        if (ret == BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT && size < limit) {
            room = room > limit / 2 ? limit : room * 2;
            continue;
        }
        if (ret == BROTLI_DECODER_RESULT_ERROR) {
            BrotliDecoderErrorCode error = BrotliDecoderGetErrorCode(brotli);

            out->clear();
            m_Error        = error;
            m_ErrorCode    = std::string("ERR_") + BrotliDecoderErrorString(error);
            m_ErrorMessage = "Decompression failed";

            return false;
        }
        if (ret == BROTLI_DECODER_RESULT_NEEDS_MORE_INPUT && flush == kFinish) {
            out->clear();
            return this->fail(Z_BUF_ERROR, "unexpected end of file");
        }

        m_Ended = ret == BROTLI_DECODER_RESULT_SUCCESS;
        break;
    }

    out->resize(size);

    return true;
}
// }}}

} // namespace Core
} // namespace Nidium
