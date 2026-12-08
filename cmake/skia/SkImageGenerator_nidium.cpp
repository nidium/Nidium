/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// Replaces skia/src/ports/SkImageGenerator_skia.cpp : skia codecs are tried first
// (GIF, BMP, WBMP), everything else (PNG, JPEG, WebP, ...) is left to CoreGraphics.
#include "SkCodecImageGenerator.h"
#include "SkData.h"
#include "SkImageGeneratorCG.h"

std::unique_ptr<SkImageGenerator> SkImageGenerator::MakeFromEncodedImpl(sk_sp<SkData> data)
{
    std::unique_ptr<SkImageGenerator> generator
        = SkCodecImageGenerator::MakeFromEncodedCodec(data);

    if (generator) {
        return generator;
    }

    return std::unique_ptr<SkImageGenerator>(
        SkImageGeneratorCG::NewFromEncodedCG(data.get()));
}
