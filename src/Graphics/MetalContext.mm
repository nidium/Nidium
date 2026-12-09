/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/MetalContext.h"

#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_metal.h>

#include "include/core/SkColorSpace.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkSurface.h"
#include "include/core/SkSurfaceProps.h"
#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrContextOptions.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"
#include "include/gpu/ganesh/mtl/GrMtlBackendContext.h"
#include "include/gpu/ganesh/mtl/GrMtlBackendSemaphore.h"
#include "include/gpu/ganesh/mtl/GrMtlBackendSurface.h"
#include "include/gpu/ganesh/mtl/GrMtlDirectContext.h"
#include "include/gpu/ganesh/mtl/GrMtlTypes.h"

#include "Core/Utils.h"

/* The file is built without ARC : what is kept is retained by hand */

namespace Nidium {
namespace Graphics {

/* The one of the window, for the textures made before or without it */
static id<MTLDevice> g_Device = nil;

static id<MTLDevice> Device()
{
    if (!g_Device) {
        g_Device = MTLCreateSystemDefaultDevice();
    }

    return g_Device;
}

MetalContext *MetalContext::Create(SDL_Window *window)
{
    @autoreleasepool {
        id<MTLDevice> device = Device();

        if (!device) {
            ndm_log(NDM_LOG_ERROR, "MetalContext", "No Metal device");
            return nullptr;
        }

        SDL_MetalView view = SDL_Metal_CreateView(window);

        if (!view) {
            ndm_logf(NDM_LOG_ERROR, "MetalContext", "Can't create the Metal view : %s",
                     SDL_GetError());
            return nullptr;
        }

        CAMetalLayer *layer = (CAMetalLayer *)SDL_Metal_GetLayer(view);

        layer.device      = device;
        layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        /* The window is read back (screenshots, tests) */
        layer.framebufferOnly = NO;
        layer.opaque          = YES;

        MetalContext *self = new MetalContext();

        self->m_View   = view;
        self->m_Layer  = [layer retain];
        self->m_Device = [device retain];
        self->m_Queue  = [device newCommandQueue];

        ndm_logf(NDM_LOG_INFO, "MetalContext", "Metal device : %s",
                 [[device name] UTF8String]);

        return self;
    }
}

MetalContext::~MetalContext()
{
    m_Surface.reset();

    [(id)m_Drawable release];
    [(id)m_Queue release];
    [(id)m_Device release];
    [(id)m_Layer release];

    if (m_View) {
        SDL_Metal_DestroyView(m_View);
    }
}

sk_sp<GrDirectContext> MetalContext::createGrContext(const GrContextOptions &options)
{
    GrMtlBackendContext backend;

    backend.fDevice.retain((GrMTLHandle)m_Device);
    backend.fQueue.retain((GrMTLHandle)m_Queue);

    return GrDirectContexts::MakeMetal(backend, options);
}

sk_sp<SkSurface> MetalContext::nextSurface(GrDirectContext *gr)
{
    if (!gr) {
        return nullptr;
    }

    /* The loop of nidium has no pool of its own, and a drawable is autoreleased */
    @autoreleasepool {
        id<CAMetalDrawable> drawable = [(CAMetalLayer *)m_Layer nextDrawable];

        if (!drawable) {
            return nullptr;
        }

        id<MTLTexture> texture = drawable.texture;
        GrMtlTextureInfo info;

        info.fTexture.retain((GrMTLHandle)texture);

        SkSurfaceProps props(0, kUnknown_SkPixelGeometry);

        sk_sp<SkSurface> surface = SkSurfaces::WrapBackendRenderTarget(
            gr,
            GrBackendRenderTargets::MakeMtl(static_cast<int>(texture.width),
                                            static_cast<int>(texture.height), info),
            kTopLeft_GrSurfaceOrigin, kBGRA_8888_SkColorType, nullptr, &props);

        if (!surface) {
            return nullptr;
        }

        [(id)m_Drawable release];

        m_Drawable  = [drawable retain];
        m_Surface   = surface;
        m_Presented = false;

        return surface;
    }
}

void MetalContext::present(GrDirectContext *gr)
{
    if (!m_Drawable || m_Presented || !gr) {
        return;
    }

    @autoreleasepool {
        gr->flush(m_Surface.get(), SkSurfaces::BackendSurfaceAccess::kPresent,
                  GrFlushInfo());
        gr->submit();

        /* After the commands of Skia, in the same queue */
        id<MTLCommandBuffer> buffer = [(id<MTLCommandQueue>)m_Queue commandBuffer];

        [buffer presentDrawable:(id<CAMetalDrawable>)m_Drawable];
        [buffer commit];
    }

    /*
        The drawable is kept until the next one : its texture is what the
        window shows, and what readPixels() gives.
    */
    m_Presented = true;
}

bool MetalContext::readPixels(GrDirectContext *gr, uint8_t *pixels, int width, int height)
{
    if (!m_Surface || !gr || width <= 0 || height <= 0) {
        return false;
    }

    @autoreleasepool {
        return m_Surface->readPixels(
            SkImageInfo::Make(width, height, kRGBA_8888_SkColorType, kPremul_SkAlphaType),
            pixels, static_cast<size_t>(width) * 4, 0, 0);
    }
}

void MetalContext::setDisplaySync(bool enabled)
{
    [(CAMetalLayer *)m_Layer setDisplaySyncEnabled:enabled ? YES : NO];
}

uint64_t MetalContext::DeviceRegistryID()
{
    id<MTLDevice> device = Device();

    return device ? [device registryID] : 0;
}

void *MetalContext::Event()
{
    static id<MTLSharedEvent> event = nil;

    if (!event) {
        event = [Device() newSharedEvent];
    }

    return event;
}

uint64_t MetalContext::SignalWhenDrawn(GrDirectContext *gr, SkSurface *surface)
{
    static uint64_t value = 0;

    void *event = Event();

    if (!gr || !surface || !event) {
        return 0;
    }

    @autoreleasepool {
        /* Skia takes a reference of the event each time it wraps one */
        GrBackendSemaphore semaphore = GrBackendSemaphores::MakeMtl(
            (GrMTLHandle)[(id<MTLSharedEvent>)event retain], value + 1);
        GrFlushInfo info;

        info.fNumSemaphores    = 1;
        info.fSignalSemaphores = &semaphore;

        if (gr->flush(surface, SkSurfaces::BackendSurfaceAccess::kNoAccess, info)
            != GrSemaphoresSubmitted::kYes) {
            /* Nothing will signal : wait for the GPU instead */
            gr->submit(GrSyncCpu::kYes);

            return 0;
        }

        gr->submit();
    }

    return ++value;
}

void *MetalContext::TextureOf(SkSurface *surface)
{
    if (!surface) {
        return nullptr;
    }

    GrBackendTexture texture = SkSurfaces::GetBackendTexture(
        surface, SkSurfaces::BackendHandleAccess::kFlushRead);
    GrMtlTextureInfo info;

    if (!texture.isValid() || !GrBackendTextures::GetMtlTextureInfo(texture, &info)) {
        return nullptr;
    }

    /* Owned by the surface */
    return const_cast<void *>(info.fTexture.get());
}

bool MetalContext::WrapIOSurface(IOSurfaceRef surface, int plane, Format format,
                                 int width, int height, GrBackendTexture *out)
{
    MTLPixelFormat pixelFormat;

    switch (format) {
        case kBGRA8_Format:
            pixelFormat = MTLPixelFormatBGRA8Unorm;
            break;
        case kR8_Format:
            pixelFormat = MTLPixelFormatR8Unorm;
            break;
        case kRG8_Format:
            pixelFormat = MTLPixelFormatRG8Unorm;
            break;
        default:
            return false;
    }

    id<MTLDevice> device = Device();

    if (!device || !surface || width <= 0 || height <= 0) {
        return false;
    }

    @autoreleasepool {
        MTLTextureDescriptor *descriptor =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:pixelFormat
                                                               width:width
                                                              height:height
                                                           mipmapped:NO];

        descriptor.usage = MTLTextureUsageShaderRead;

        id<MTLTexture> texture = [device newTextureWithDescriptor:descriptor
                                                        iosurface:surface
                                                            plane:plane];

        if (!texture) {
            return false;
        }

        GrMtlTextureInfo info;

        /* Takes the reference of "new" */
        info.fTexture.reset((GrMTLHandle)texture);

        *out = GrBackendTextures::MakeMtl(width, height, skgpu::Mipmapped::kNo, info);
    }

    return out->isValid();
}

} // namespace Graphics
} // namespace Nidium
