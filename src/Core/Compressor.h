/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_compressor_h__
#define core_compressor_h__

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <string>
#include <vector>

namespace Nidium {
namespace Core {

// {{{ Compressor
/*
    Compresses or decompresses bytes that come in pieces : gzip, deflate (with the header of zlib or
    without), and brotli, only to decompress. What node:zlib is made on, whose behaviors these are.
    One thread at a time.
*/
class Compressor
{
public:
    /* The numbers are the ones of zlib.constants in Node.js */
    enum Mode
    {
        kMode_Deflate       = 1,
        kMode_Inflate       = 2,
        kMode_Gzip          = 3,
        kMode_Gunzip        = 4,
        kMode_DeflateRaw    = 5,
        kMode_InflateRaw    = 6,
        /* The header says if it's a gzip or a deflate */
        kMode_Unzip         = 7,
        kMode_BrotliDecode  = 8
    };

    struct Options
    {
        Mode mode = kMode_Gzip;
        /* 0 to decompress : what the header says */
        int windowBits = 15;
        int level      = -1;
        int memLevel   = 8;
        int strategy   = 0;
        /* A gzip that follows another is read too */
        bool several   = true;
        std::vector<uint8_t> dictionary;
        /* BrotliDecoderParameter, value */
        std::vector<std::pair<int, uint32_t>> params;
    };

    explicit Compressor(Options &&options);
    ~Compressor();

    Compressor(const Compressor &)            = delete;
    Compressor &operator=(const Compressor &) = delete;

    /*
        Reads |data| and adds what it gives to |out|, |limit| bytes at most. What was read is taken off
        |len| : when |limit| was reached, to call again with the rest and the same |flush| (Z_NO_FLUSH,
        Z_FINISH... or, for brotli, a BrotliEncoderOperation). false for an error.
    */
    bool run(const uint8_t *data, size_t *len, int flush, size_t limit, std::vector<uint8_t> *out);

    /* Ready for other data, with the same options */
    void reset();
    /* While it compresses */
    bool setParams(int level, int strategy);

    /* The compressed data has its end : what follows isn't of it */
    bool ended() const
    {
        return m_Ended;
    }

    /* The last error : Z_DATA_ERROR... (a BrotliDecoderErrorCode), its name and what it says */
    int error() const
    {
        return m_Error;
    }
    const std::string &errorCode() const
    {
        return m_ErrorCode;
    }
    const std::string &errorMessage() const
    {
        return m_ErrorMessage;
    }

private:
    struct State;

    bool start();
    void stop();
    bool runZlib(const uint8_t *data, size_t *len, int flush, size_t limit, std::vector<uint8_t> *out);
    bool runBrotli(const uint8_t *data, size_t *len, int flush, size_t limit, std::vector<uint8_t> *out);
    bool fail(int error, const char *message);

    Options m_Options;
    std::unique_ptr<State> m_State;
    bool m_Started = false;
    bool m_Ended   = false;
    int m_Error    = 0;
    std::string m_ErrorCode, m_ErrorMessage;
};
// }}}

} // namespace Core
} // namespace Nidium

#endif
