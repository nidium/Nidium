/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/GraphitePipelines.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "include/core/SkColorSpace.h"
#include "include/core/SkImageInfo.h"
#include "include/gpu/graphite/Context.h"
#include "include/gpu/graphite/GraphiteTypes.h"
#include "include/gpu/graphite/PrecompileContext.h"
#include "include/gpu/graphite/precompile/PaintOptions.h"
#include "include/gpu/graphite/precompile/Precompile.h"
#include "include/gpu/graphite/precompile/PrecompileShader.h"

#include "Core/FileSystem.h"

namespace graphite = skgpu::graphite;

namespace Nidium {
namespace Graphics {

GraphitePipelines::GraphitePipelines()
{
    const char *path = getenv("NIDIUM_GRAPHITE_PIPELINES");

    if (!path) {
        return;
    }

    m_Path = path;

    if (FILE *file = Core::FileSystem::Open(path, "rb")) {
        uint32_t size = 0;

        while (fread(&size, sizeof(size), 1, file) == 1 && size > 0 && size < 1024 * 1024) {
            sk_sp<SkData> key = SkData::MakeUninitialized(size);

            if (fread(key->writable_data(), 1, size, file) != size) {
                break;
            }

            m_Keys.push_back(std::move(key));
        }

        fclose(file);
    }
}

GraphitePipelines::~GraphitePipelines()
{
    m_Ended = true;

    if (m_Thread.joinable()) {
        m_Thread.join();
    }
}

void GraphitePipelines::prepare(graphite::ContextOptions *options)
{
    if (!m_Path.empty()) {
        options->fPipelineCallbackContext = this;
        options->fPipelineCachingCallback = GraphitePipelines::Used;
    }
}

void GraphitePipelines::start(graphite::Context *context)
{
    const bool common = !getenv("NIDIUM_NO_PRECOMPILE");

    if (!common && m_Keys.empty()) {
        return;
    }

    m_Thread = std::thread([this, common, keys = m_Keys, compiler = context->makePrecompileContext()] {
        /* One of another version of Skia is refused. No log : it's for the threads of nidium */
        for (const sk_sp<SkData> &key : keys) {
            if (m_Ended) {
                return;
            }

            compiler->precompile(key);
        }

        if (common) {
            this->compileCommon(compiler.get());
        }
    });
}

/*
    Only puts them in the queue of the threads, after what a frame waits for (GraphiteWorkers). What's needed first
    comes first.
*/
void GraphitePipelines::compileCommon(graphite::PrecompileContext *compiler) const
{
    using graphite::DrawTypeFlags;
    using graphite::PaintOptions;
    using graphite::PrecompileShader;
    namespace Shaders = graphite::PrecompileShaders;

    /* A frame (or a layer) without a path, and one that has some */
    const graphite::RenderPassProperties flat{ graphite::DepthStencilFlags::kDepth, kBGRA_8888_SkColorType, nullptr, false };
    const graphite::RenderPassProperties paths{ graphite::DepthStencilFlags::kDepthStencil, kBGRA_8888_SkColorType, nullptr, true };
    const graphite::RenderPassProperties passes[] = { flat, paths };

    const SkColorInfo pixels(kRGBA_8888_SkColorType, kPremul_SkAlphaType, nullptr);

    const sk_sp<PrecompileShader> images[]
        = { Shaders::Image(Shaders::ImageShaderFlags::kNoAlphaNoCubic, { &pixels, 1 }, {}) };
    /* The ones of CSS (BoxLayers.cpp) */
    const SkGradient::Interpolation premultiplied
        = { SkGradient::Interpolation::InPremul::kYes };
    const sk_sp<PrecompileShader> gradients[]
        = { Shaders::LinearGradient(Shaders::GradientShaderFlags::kSmall,
                                    premultiplied),
            Shaders::RadialGradient(Shaders::GradientShaderFlags::kSmall,
                                    premultiplied) };

    const DrawTypeFlags clipped = DrawTypeFlags::kAnalyticClip;
    const auto run = [&](const PaintOptions &paint, int types) {
        if (!m_Ended) {
            graphite::Precompile(compiler, paint, static_cast<DrawTypeFlags>(types), passes);
        }
    };

    PaintOptions color, clear, image, fadedImage, gradient, fadedGradient;

    /* An opaque color replaces what was there, when nothing smooths its edges : it has other pipelines */
    clear.setPaintColorIsOpaque(false);
    image.setShaders(images);
    fadedImage.setShaders(images);
    fadedImage.setPaintColorIsOpaque(false);
    gradient.setShaders(gradients);
    gradient.setDither(true);
    fadedGradient.setShaders(gradients);
    fadedGradient.setDither(true);
    fadedGradient.setPaintColorIsOpaque(false);

    /* |clipped| (round corners) is instead of the ones without a clip */
    run(color, DrawTypeFlags::kSimpleShape | DrawTypeFlags::kBitmapText_Mask);
    run(clear, DrawTypeFlags::kSimpleShape | DrawTypeFlags::kDropShadows);
    run(image, DrawTypeFlags::kSimpleShape);
    run(clear, DrawTypeFlags::kSimpleShape | DrawTypeFlags::kBitmapText_Mask | DrawTypeFlags::kDropShadows | clipped);
    run(gradient, DrawTypeFlags::kAnalyticRRect | DrawTypeFlags::kNonAAFillRect);
    run(color, DrawTypeFlags::kNonSimpleShape);
    run(clear, DrawTypeFlags::kNonSimpleShape);
    run(clear, DrawTypeFlags::kNonSimpleShape | clipped);
    run(fadedImage, DrawTypeFlags::kSimpleShape);
    run(image, DrawTypeFlags::kSimpleShape | clipped);
    run(color, DrawTypeFlags::kBitmapText_Color);
    run(clear, DrawTypeFlags::kBitmapText_Color);
    run(fadedGradient, DrawTypeFlags::kAnalyticRRect | DrawTypeFlags::kNonAAFillRect);
    run(gradient, DrawTypeFlags::kAnalyticRRect | DrawTypeFlags::kNonAAFillRect | clipped);
    run(fadedGradient, DrawTypeFlags::kAnalyticRRect | DrawTypeFlags::kNonAAFillRect | clipped);
}

void GraphitePipelines::Used(void *arg, graphite::ContextOptions::PipelineCacheOp op, const std::string &, uint32_t,
                             bool fromPrecompile, sk_sp<SkData> key)
{
    GraphitePipelines *self = static_cast<GraphitePipelines *>(arg);

    if (op != graphite::ContextOptions::PipelineCacheOp::kAddingPipeline || fromPrecompile || !key) {
        return;
    }

    std::lock_guard<std::mutex> lock(self->m_Lock);

    for (const sk_sp<SkData> &known : self->m_Keys) {
        if (known->equals(key.get())) {
            return;
        }
    }

    if (FILE *file = Core::FileSystem::Open(self->m_Path.c_str(), "ab")) {
        const uint32_t size = static_cast<uint32_t>(key->size());

        fwrite(&size, sizeof(size), 1, file);
        fwrite(key->data(), 1, size, file);
        fclose(file);
    }

    self->m_Keys.push_back(std::move(key));
}

} // namespace Graphics
} // namespace Nidium
