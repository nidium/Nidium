/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "compression_utils_portable.h"

#include <string.h>

namespace zlib_internal {

/* windowBits of zlib : 15 bits of window, +16 for a gzip wrapper, negative for none */
static int WindowBits(WrapperType type)
{
    switch (type) {
        case GZIP:
            return 15 + 16;
        case ZRAW:
            return -15;
        default:
            return 15;
    }
}

uLongf GzipExpectedCompressedSize(uLongf input_size)
{
    /* compressBound() is for the zlib wrapper (6 bytes), the gzip one has 18 */
    return compressBound(input_size) + 12;
}

uint32_t GetGzipUncompressedSize(const Bytef *compressed_data, size_t length)
{
    uint32_t size;

    /* The last 4 bytes of a gzip stream : the size of the data, little endian */
    if (length < sizeof(size)) {
        return 0;
    }

    const Bytef *end = compressed_data + length - sizeof(size);

    size = static_cast<uint32_t>(end[0]) | static_cast<uint32_t>(end[1]) << 8
           | static_cast<uint32_t>(end[2]) << 16 | static_cast<uint32_t>(end[3]) << 24;

    return size;
}

int CompressHelper(WrapperType wrapper_type, Bytef *dest, uLongf *dest_length,
                   const Bytef *source, uLong source_length, int compression_level,
                   void *(*)(size_t), void (*)(void *))
{
    z_stream stream;
    memset(&stream, 0, sizeof(stream));

    int err = deflateInit2(&stream, compression_level, Z_DEFLATED,
                           WindowBits(wrapper_type), 8, Z_DEFAULT_STRATEGY);
    if (err != Z_OK) {
        return err;
    }

    stream.next_in   = const_cast<Bytef *>(source);
    stream.avail_in  = static_cast<uInt>(source_length);
    stream.next_out  = dest;
    stream.avail_out = static_cast<uInt>(*dest_length);

    err = deflate(&stream, Z_FINISH);
    if (err != Z_STREAM_END) {
        deflateEnd(&stream);
        return err == Z_OK ? Z_BUF_ERROR : err;
    }

    *dest_length = stream.total_out;

    return deflateEnd(&stream);
}

int GzipCompressHelper(Bytef *dest, uLongf *dest_length, const Bytef *source,
                       uLong source_length, void *(*malloc_fn)(size_t),
                       void (*free_fn)(void *))
{
    return CompressHelper(GZIP, dest, dest_length, source, source_length,
                          Z_DEFAULT_COMPRESSION, malloc_fn, free_fn);
}

int UncompressHelper(WrapperType wrapper_type, Bytef *dest, uLongf *dest_length,
                     const Bytef *source, uLong source_length)
{
    z_stream stream;
    memset(&stream, 0, sizeof(stream));

    stream.next_in   = const_cast<Bytef *>(source);
    stream.avail_in  = static_cast<uInt>(source_length);
    stream.next_out  = dest;
    stream.avail_out = static_cast<uInt>(*dest_length);

    int err = inflateInit2(&stream, WindowBits(wrapper_type));
    if (err != Z_OK) {
        return err;
    }

    err = inflate(&stream, Z_FINISH);
    if (err != Z_STREAM_END) {
        inflateEnd(&stream);
        if (err == Z_NEED_DICT || (err == Z_BUF_ERROR && stream.avail_in == 0)) {
            return Z_DATA_ERROR;
        }
        return err;
    }

    *dest_length = stream.total_out;

    return inflateEnd(&stream);
}

int GzipUncompressHelper(Bytef *dest, uLongf *dest_length, const Bytef *source,
                         uLong source_length)
{
    return UncompressHelper(GZIP, dest, dest_length, source, source_length);
}

} // namespace zlib_internal
