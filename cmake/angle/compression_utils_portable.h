/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
/*
    libANGLE compresses its program binaries with the helpers that chromium
    adds to its copy of zlib (third_party/zlib/google), which isn't part of
    the sources of ANGLE. These are the ones it uses, on the zlib of nidium.
*/
#ifndef nidium_angle_compression_utils_portable_h__
#define nidium_angle_compression_utils_portable_h__

#include <stdint.h>

#include <zlib.h>

namespace zlib_internal {

enum WrapperType { ZLIB, GZIP, ZRAW };

uLongf GzipExpectedCompressedSize(uLongf input_size);

uint32_t GetGzipUncompressedSize(const Bytef *compressed_data, size_t length);

int CompressHelper(WrapperType wrapper_type, Bytef *dest, uLongf *dest_length,
                   const Bytef *source, uLong source_length, int compression_level,
                   void *(*malloc_fn)(size_t), void (*free_fn)(void *));

int GzipCompressHelper(Bytef *dest, uLongf *dest_length, const Bytef *source,
                       uLong source_length, void *(*malloc_fn)(size_t),
                       void (*free_fn)(void *));

int UncompressHelper(WrapperType wrapper_type, Bytef *dest, uLongf *dest_length,
                     const Bytef *source, uLong source_length);

int GzipUncompressHelper(Bytef *dest, uLongf *dest_length, const Bytef *source,
                         uLong source_length);

} // namespace zlib_internal

#endif
