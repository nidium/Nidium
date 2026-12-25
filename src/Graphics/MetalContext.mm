/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/MetalContext.h"
#include "Interface/FrameTrace.h"

#import <Foundation/Foundation.h>
#include <TargetConditionals.h>
#if TARGET_OS_OSX
#import <AppKit/AppKit.h>
#endif
#import <IOSurface/IOSurfaceRef.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>

#include <math.h>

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
#ifdef NIDIUM_GRAPHITE
#include "include/gpu/graphite/Surface.h"
#include "include/gpu/graphite/mtl/MtlGraphiteTypes_cpp.h"

#include "Graphics/GraphiteContext.h"
#endif
#ifdef NIDIUM_DAWN
#include <dawn/native/MetalBackend.h>

#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"

#include "Graphics/DawnDevice.h"

/* Skia only declares them for itself (DawnGraphiteUtils.h) */
namespace skgpu::graphite::BackendTextures {
WGPUTexture GetDawnTexturePtr(const BackendTexture &);
WGPUTextureView GetDawnTextureViewPtr(const BackendTexture &);
}
#endif

#include "Core/Utils.h"
#ifdef NIDIUM_DAWN
#include "Graphics/IOSurfaceImage.h"
#endif

/* The file is built without ARC : what is kept is retained by hand */

namespace Nidium {
namespace Graphics {

/*
    The layer that is drawn in goes in |host|. On iOS under the subviews of its view : UIKit puts
    the layer of a subview right above the one of the subview before, so above this one it would be
    under it, and the field typed in (NidiumTextInput) has the caret and the selection UIKit draws
*/
static void AddLayer(CALayer *host, CALayer *layer)
{
#if TARGET_OS_IPHONE
    [host insertSublayer:layer atIndex:0];
#else
    [host addSublayer:layer];
#endif
}

/* More would mean the window server is several frames late */
static const size_t kMaxBuffers = 4;

/* The one of the window, for the textures made before or without it */
static id<MTLDevice> g_Device = nil;

static id<MTLDevice> Device()
{
    if (!g_Device) {
        g_Device = MTLCreateSystemDefaultDevice();
    }

    return g_Device;
}

#ifdef NIDIUM_DAWN
/*
    |surface| as a texture of Dawn (to release), null when it can't be. Its access is never given back : with
    Metal it only says what to wait for, and who draws in a surface waits until its commands are scheduled.
*/
static WGPUTexture ImportIOSurface(SkiaGPU *gpu, IOSurfaceRef surface, WGPUTextureUsage usage)
{
    WGPUSharedTextureMemoryIOSurfaceDescriptor io      = WGPU_SHARED_TEXTURE_MEMORY_IO_SURFACE_DESCRIPTOR_INIT;
    WGPUSharedTextureMemoryDescriptor descriptor       = WGPU_SHARED_TEXTURE_MEMORY_DESCRIPTOR_INIT;
    WGPUSharedTextureMemoryBeginAccessDescriptor begin = WGPU_SHARED_TEXTURE_MEMORY_BEGIN_ACCESS_DESCRIPTOR_INIT;
    WGPUTextureDescriptor shape                        = WGPU_TEXTURE_DESCRIPTOR_INIT;
    WGPUSharedTextureMemoryProperties properties       = WGPU_SHARED_TEXTURE_MEMORY_PROPERTIES_INIT;

    io.ioSurface           = surface;
    descriptor.nextInChain = &io.chain;
    begin.initialized      = true;

    WGPUSharedTextureMemory memory = wgpuDeviceImportSharedTextureMemory(gpu->dawn()->device(), &descriptor);

    if (!memory) {
        return nullptr;
    }

    WGPUTexture texture = nullptr;

    if (wgpuSharedTextureMemoryGetProperties(memory, &properties) == WGPUStatus_Success) {
        shape.usage  = usage;
        shape.size   = properties.size;
        shape.format = properties.format;
        texture      = wgpuSharedTextureMemoryCreateTexture(memory, &shape);

        if (texture && wgpuSharedTextureMemoryBeginAccess(memory, texture, &begin) != WGPUStatus_Success) {
            wgpuTextureRelease(texture);
            texture = nullptr;
        }
    }

    /* The texture keeps what it needs of it */
    wgpuSharedTextureMemoryRelease(memory);

    return texture;
}

static const WGPUTextureUsage kDrawnUsage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding
                                            | WGPUTextureUsage_CopySrc | WGPUTextureUsage_CopyDst;
#endif

MetalContext *MetalContext::Create(void *hostLayer, void *view)
{
    @autoreleasepool {
        id<MTLDevice> device = Device();

        if (!device) {
            ndm_log(NDM_LOG_ERROR, "MetalContext", "No Metal device");
            return nullptr;
        }

        CALayer *host = (CALayer *)hostLayer;

        if (!host) {
            ndm_log(NDM_LOG_ERROR, "MetalContext", "No layer to draw in");
            return nullptr;
        }

        /*
            The layer of the view is only where ours is : if it's a
            CAMetalLayer, none of its drawables is ever asked
        */
        CALayer *layer = [CALayer layer];

        layer.frame = host.bounds;
#if TARGET_OS_OSX
        layer.autoresizingMask = kCALayerWidthSizable | kCALayerHeightSizable;
#endif
        /* An image always fills the window : stretched while it's resized */
        layer.contentsGravity = kCAGravityResize;
        layer.opaque          = YES;
        /* Nothing is animated when the image or the size changes */
        layer.actions = @{
            @"contents" : [NSNull null],
            @"bounds" : [NSNull null],
            @"position" : [NSNull null]
        };

        AddLayer(host, layer);

        MetalContext *self = new MetalContext();

        self->m_View   = view;
        self->m_Host   = [host retain];
        self->m_Layer  = [layer retain];
        self->m_Device = [device retain];
        self->m_Queue  = [device newCommandQueue];

        ndm_logf(NDM_LOG_INFO, "MetalContext", "Metal device : %s",
                 [[device name] UTF8String]);

        return self;
    }
}

void MetalContext::setHost(void *hostLayer, void *view)
{
    CALayer *host  = (CALayer *)hostLayer;
    CALayer *layer = (CALayer *)m_Layer;

    if (!host || host == m_Host) {
        return;
    }

    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    [layer removeFromSuperlayer];
    layer.frame = host.bounds;
    AddLayer(host, layer);
    [CATransaction commit];

    [(id)m_Host release];
    m_Host = [host retain];
    m_View = view;

    /* What the new host shows is drawn entirely */
    this->damageAll();
}

MetalContext::~MetalContext()
{
    m_Surface.reset();
    this->releaseBuffers();

    [(id)m_Queue release];
    [(id)m_Device release];
    [(id)m_Layer release];
    [(id)m_Host release];
}

sk_sp<SkiaGPU> MetalContext::createGrContext(const GrContextOptions &options)
{
#if defined(NIDIUM_DAWN)
    std::unique_ptr<DawnDevice> dawn = DawnDevice::Create(WGPUBackendType_Metal);

    return dawn ? GraphiteContext::CreateDawn(std::move(dawn)) : nullptr;
#elif defined(NIDIUM_GRAPHITE)
    return GraphiteContext::CreateMetal(m_Device, m_Queue);
#else
    GrMtlBackendContext backend;

    backend.fDevice.retain((GrMTLHandle)m_Device);
    backend.fQueue.retain((GrMTLHandle)m_Queue);

    return GrDirectContexts::MakeMetal(backend, options);
#endif
}

void MetalContext::releaseBuffers()
{
    for (Buffer &buffer : m_Buffers) {
        buffer.m_Surface.reset();

        if (buffer.m_IOSurface) {
            CFRelease(buffer.m_IOSurface);
        }
    }

    m_Buffers.clear();
    m_Current = -1;
}

bool MetalContext::createBuffer(SkiaGPU *gr, int width, int height, Buffer *out)
{
    NSDictionary *properties = @{
        (id)kIOSurfaceWidth : @(width),
        (id)kIOSurfaceHeight : @(height),
        (id)kIOSurfaceBytesPerElement : @4,
        (id)kIOSurfacePixelFormat : @((uint32_t)'BGRA')
    };

    IOSurfaceRef surface = IOSurfaceCreate((CFDictionaryRef)properties);

    if (!surface) {
        ndm_logf(NDM_LOG_ERROR, "MetalContext", "Can't create an IOSurface of %dx%d", width,
                 height);
        return false;
    }

    SkSurfaceProps props(0, kUnknown_SkPixelGeometry);

#ifdef NIDIUM_DAWN
    WGPUTexture texture = ImportIOSurface(gr, surface, kDrawnUsage);

    if (!texture) {
        CFRelease(surface);
        return false;
    }

    out->m_Surface = SkSurfaces::WrapBackendTexture(gr->recorder(), skgpu::graphite::BackendTextures::MakeDawn(texture),
                                                    kBGRA_8888_SkColorType, nullptr, &props);

    /* The surface has its reference */
    wgpuTextureRelease(texture);
#else
    MTLTextureDescriptor *descriptor =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                           width:width
                                                          height:height
                                                       mipmapped:NO];

    /* Read back too : screenshots, tests */
    descriptor.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;

    id<MTLTexture> texture = [(id<MTLDevice>)m_Device newTextureWithDescriptor:descriptor
                                                                    iosurface:surface
                                                                        plane:0];

    if (!texture) {
        CFRelease(surface);
        return false;
    }

#ifdef NIDIUM_GRAPHITE
    out->m_Surface = SkSurfaces::WrapBackendTexture(
        gr->recorder(), skgpu::graphite::BackendTextures::MakeMetal({ width, height }, texture),
        kBGRA_8888_SkColorType, nullptr, &props);

    /* The surface has its reference */
    [texture release];
#else
    GrMtlTextureInfo info;

    /* Takes the reference of "new" */
    info.fTexture.reset((GrMTLHandle)texture);

    out->m_Surface = SkSurfaces::WrapBackendRenderTarget(
        gr, GrBackendRenderTargets::MakeMtl(width, height, info), kTopLeft_GrSurfaceOrigin,
        kBGRA_8888_SkColorType, nullptr, &props);
#endif
#endif

    if (!out->m_Surface) {
        CFRelease(surface);
        return false;
    }

    out->m_IOSurface   = surface;
    out->m_Width       = width;
    out->m_Height      = height;
    out->m_PresentedAt = 0;

    return true;
}

void MetalContext::addDamage(const SkRegion &damage)
{
    for (Buffer &buffer : m_Buffers) {
        if (buffer.m_Stale) {
            continue;
        }

        buffer.m_Dirty.op(damage, SkRegion::kUnion_Op);

        /* Too many pieces cost more than what they save */
        if (buffer.m_Dirty.computeRegionComplexity() > 256) {
            buffer.m_Dirty.setRect(buffer.m_Dirty.getBounds());
        }
    }
}

void MetalContext::damageAll()
{
    for (Buffer &buffer : m_Buffers) {
        buffer.m_Stale = true;
        buffer.m_Dirty.setEmpty();
    }
}

sk_sp<SkSurface> MetalContext::nextSurface(SkiaGPU *gr, SkRegion *dirty)
{
    if (!gr) {
        return nullptr;
    }

    @autoreleasepool {
        CALayer *host = (CALayer *)m_Host;
        /* In pixels : the view keeps the scale of its layer */
        CGSize size   = host.bounds.size;
        CGFloat scale = host.contentsScale;
        int width     = nidium_max(static_cast<int>(lround(size.width * scale)), 1);
        int height    = nidium_max(static_cast<int>(lround(size.height * scale)), 1);

        /*
            Our layer has the size of its host : AppKit makes it follow (its
            autoresizingMask), UIKit doesn't (a rotation, a split view on an iPad)
        */
        CALayer *layer = (CALayer *)m_Layer;

        if (!CGRectEqualToRect(layer.frame, host.bounds)) {
            [CATransaction begin];
            [CATransaction setDisableActions:YES];
            layer.frame = host.bounds;
            [CATransaction commit];
        }

        if (!m_Buffers.empty()
            && (m_Buffers[0].m_Width != width || m_Buffers[0].m_Height != height)) {
            /* The window was resized. The layer keeps the one it shows */
            m_Surface.reset();
            this->releaseBuffers();
        }

        /*
            The image the layer has is the last one presented. Any other
            will do if the window server is done with it; if none is, a new
            one while there are few, then the one presented the longest ago.
        */
        int found = -1, oldest = -1;
        uint64_t last = 0;

        for (const Buffer &buffer : m_Buffers) {
            last = nidium_max(last, buffer.m_PresentedAt);
        }

        for (int i = 0; i < static_cast<int>(m_Buffers.size()); i++) {
            const Buffer &buffer = m_Buffers[i];

            if (buffer.m_PresentedAt == last && last != 0) {
                continue;
            }

            if (i == m_Current || !IOSurfaceIsInUse(buffer.m_IOSurface)) {
                found = i;
                break;
            }

            if (oldest == -1 || buffer.m_PresentedAt < m_Buffers[oldest].m_PresentedAt) {
                oldest = i;
            }
        }

        if (found == -1) {
            Buffer buffer;

            if (m_Buffers.size() < kMaxBuffers && this->createBuffer(gr, width, height, &buffer)) {
                m_Buffers.push_back(buffer);
                found = static_cast<int>(m_Buffers.size()) - 1;
            } else {
                found = oldest;
            }
        }

        if (found == -1) {
            return nullptr;
        }

        m_Current   = found;
        m_Surface   = m_Buffers[found].m_Surface;
        m_Presented = false;

        if (dirty) {
            Buffer &buffer = m_Buffers[found];

            if (buffer.m_Stale) {
                dirty->setRect(SkIRect::MakeWH(buffer.m_Width, buffer.m_Height));
            } else {
                *dirty = buffer.m_Dirty;
            }

            /* Drawn by the caller */
            buffer.m_Stale = false;
            buffer.m_Dirty.setEmpty();
        }

        return m_Surface;
    }
}

void MetalContext::present(SkiaGPU *gr)
{
    if (m_Current == -1 || m_Presented || !gr) {
        return;
    }

    @autoreleasepool {
#ifdef NIDIUM_GRAPHITE
        gr->submit();
#else
        gr->flush(m_Surface.get(), SkSurfaces::BackendSurfaceAccess::kPresent,
                  GrFlushInfo());
        gr->submit();
#endif

        /*
            The window server reads the IOSurface after what draws in it
            only once these commands are scheduled : an empty buffer after
            the ones of Skia, in the same queue, tells when (a wait far
            shorter than a frame, it isn't the end of the drawing).
        */
#ifdef NIDIUM_DAWN
        dawn::native::metal::WaitForCommandsToBeScheduled(gr->dawn()->device());
#else
        id<MTLCommandBuffer> buffer = [(id<MTLCommandQueue>)m_Queue commandBuffer];

        [buffer commit];
        [buffer waitUntilScheduled];
#endif

        Buffer &current = m_Buffers[m_Current];
        CALayer *layer  = (CALayer *)m_Layer;

        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        layer.contents = (id)current.m_IOSurface;
        [CATransaction commit];

        /*
            The loop of nidium never goes back to the one of AppKit, which
            would send it. But while the user resizes the window, this frame
            is drawn from inside AppKit's loop, and AppKit sends it with the
            new size of the window : sent before, the window server would
            stretch it to the old size for a moment (the elements far from
            the left edge would wobble).
        */
#if TARGET_OS_OSX
        bool inLiveResize = m_View && ((NSView *)m_View).inLiveResize;
#else
        bool inLiveResize = false;
#endif

        if (!inLiveResize) {
            [CATransaction flush];
            Interface::FrameTrace::Count(Interface::FrameTrace::Flushes);
        } else {
            Interface::FrameTrace::Count(Interface::FrameTrace::InLiveResize);
        }

        Interface::FrameTrace::Count(Interface::FrameTrace::Presents);

        if (Interface::FrameTrace::Enabled) {
            CALayer *host = (CALayer *)m_Host;

            Interface::FrameTrace::LayerWidth  = static_cast<int>(lround(host.bounds.size.width * host.contentsScale));
            Interface::FrameTrace::LayerHeight = static_cast<int>(lround(host.bounds.size.height * host.contentsScale));
            Interface::FrameTrace::ImageWidth  = current.m_Width;
            Interface::FrameTrace::ImageHeight = current.m_Height;
        }

        current.m_PresentedAt = ++m_Presents;
    }

    /* m_Surface stays the image the window shows : what readPixels() gives */
    m_Presented = true;
}

bool MetalContext::readPixels(SkiaGPU *gr, uint8_t *pixels, int width, int height)
{
    if (!m_Surface || !gr || width <= 0 || height <= 0) {
        return false;
    }

    @autoreleasepool {
        return ReadGPUPixels(
            gr, m_Surface.get(), SkImageInfo::Make(width, height, kRGBA_8888_SkColorType, kPremul_SkAlphaType),
            pixels, static_cast<size_t>(width) * 4, 0, 0);
    }
}

uint64_t MetalContext::DeviceRegistryID()
{
    id<MTLDevice> device = Device();

    return device ? [device registryID] : 0;
}

uint64_t MetalContext::AllocatedSize()
{
    return [Device() currentAllocatedSize];
}

void *MetalContext::Event()
{
    static id<MTLSharedEvent> event = nil;

    if (!event) {
        event = [Device() newSharedEvent];
    }

    return event;
}

uint64_t MetalContext::SignalWhenDrawn(SkiaGPU *gr, SkSurface *surface)
{
    static uint64_t value = 0;

    void *event = Event();

    if (!gr || !surface || !event) {
        return 0;
    }

    @autoreleasepool {
#if defined(NIDIUM_DAWN)
        /* The surface is an IOSurface : what is scheduled after sees it, there is nothing to signal */
        gr->submit();
        dawn::native::metal::WaitForCommandsToBeScheduled(gr->dawn()->device());

        return 0;
#elif defined(NIDIUM_GRAPHITE)
        gr->submit();

        /*
            After the commands of Skia, in the same queue. Not with a semaphore of Graphite : with Metal
            it signals something that isn't the event (m159, MtlCommandBuffer::addSignalSemaphores())
        */
        id<MTLCommandBuffer> buffer = [(id<MTLCommandQueue>)gr->queue() commandBuffer];

        [buffer encodeSignalEvent:(id<MTLSharedEvent>)event value:value + 1];
        [buffer commit];
#else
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
#endif
    }

    return ++value;
}

#ifdef NIDIUM_GRAPHITE
void MetalContext::ReleaseTexture(const SkiaTexture &texture)
{
    if (!texture.isValid()) {
        return;
    }

#ifdef NIDIUM_DAWN
    if (WGPUTextureView view = skgpu::graphite::BackendTextures::GetDawnTextureViewPtr(texture)) {
        wgpuTextureViewRelease(view);
    } else {
        wgpuTextureRelease(skgpu::graphite::BackendTextures::GetDawnTexturePtr(texture));
    }
#else
    [(id<MTLTexture>)skgpu::graphite::BackendTextures::GetMtlTexture(texture) release];
#endif
}

sk_sp<SkSurface> MetalContext::MakeSharedSurface(SkiaGPU *gr, int width, int height, void **out)
{
    @autoreleasepool {
        MTLTextureDescriptor *descriptor =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                               width:width
                                                              height:height
                                                           mipmapped:NO];

        descriptor.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;

#ifdef NIDIUM_DAWN
        /* Dawn doesn't take a texture of Metal, nor does it give its own : the two have an IOSurface */
        IOSurfaceRef io = IOSurfaceImage::CreateSurface(width, height, IOSurfaceImage::kBGRA8_Format);

        if (!io) {
            return nullptr;
        }

        id<MTLTexture> texture = [Device() newTextureWithDescriptor:descriptor iosurface:io plane:0];
        WGPUTexture drawn      = texture ? ImportIOSurface(gr, io, kDrawnUsage) : nullptr;

        /* The textures have it */
        CFRelease(io);

        if (!drawn) {
            [texture release];
            return nullptr;
        }

        /* Releases the texture of Metal in every case */
        sk_sp<SkSurface> surface = SkSurfaces::WrapBackendTexture(
            gr->recorder(), skgpu::graphite::BackendTextures::MakeDawn(drawn), kBGRA_8888_SkColorType, nullptr, nullptr,
            [](void *arg) { [(id<MTLTexture>)arg release]; }, texture);

        wgpuTextureRelease(drawn);
        *out = surface ? texture : nullptr;

        return surface;
#else
        descriptor.storageMode = MTLStorageModePrivate;

        id<MTLTexture> texture = [Device() newTextureWithDescriptor:descriptor];

        if (!texture) {
            return nullptr;
        }

        sk_sp<SkSurface> surface = SkSurfaces::WrapBackendTexture(
            gr->recorder(), skgpu::graphite::BackendTextures::MakeMetal({ width, height }, texture),
            kBGRA_8888_SkColorType, nullptr, nullptr);

        /* The surface has its reference */
        [texture release];
        *out = surface ? texture : nullptr;

        return surface;
#endif
    }
}
#else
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
#endif

#ifdef NIDIUM_DAWN
/* The format is the one of the surface, and a plane an aspect of it, as Direct3D has them */
bool MetalContext::WrapIOSurface(SkiaGPU *gpu, IOSurfaceRef surface, int plane, Format format, int width, int height,
                                 SkiaTexture *out, bool opaque)
{
    namespace graphite = skgpu::graphite;

    if (!gpu || !surface || width <= 0 || height <= 0) {
        return false;
    }

    const bool planar   = format != kBGRA8_Format && format != kRGBA8_Format && format != kRGBA16F_Format;
    WGPUTexture texture = ImportIOSurface(gpu, surface, WGPUTextureUsage_TextureBinding
                                                            | (planar ? 0 : WGPUTextureUsage_CopySrc));

    if (!texture) {
        return false;
    }

    if (planar) {
        graphite::DawnTextureInfo info(texture);

        switch (format) {
            case kR8_Format:
                info.fViewFormat = wgpu::TextureFormat::R8Unorm;
                break;
            case kRG8_Format:
                info.fViewFormat = wgpu::TextureFormat::RG8Unorm;
                break;
            case kR16_Format:
                info.fViewFormat = wgpu::TextureFormat::R16Unorm;
                break;
            default:
                info.fViewFormat = wgpu::TextureFormat::RG16Unorm;
                break;
        }

        info.fAspect = plane == 0 ? wgpu::TextureAspect::Plane0Only : wgpu::TextureAspect::Plane1Only;
        *out         = graphite::BackendTextures::MakeDawn({ width, height }, info, texture);

        return out->isValid();
    }

    if (!opaque) {
        *out = graphite::BackendTextures::MakeDawn(texture);

        return out->isValid();
    }

    /* A view of the texture, that gives one for its alpha. It keeps the texture */
    WGPUTextureComponentSwizzleDescriptor swizzle = WGPU_TEXTURE_COMPONENT_SWIZZLE_DESCRIPTOR_INIT;
    WGPUTextureViewDescriptor descriptor          = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;

    swizzle.swizzle.a      = WGPUComponentSwizzle_One;
    descriptor.nextInChain = &swizzle.chain;

    WGPUTextureView view = wgpuTextureCreateView(texture, &descriptor);

    if (view) {
        *out = graphite::BackendTextures::MakeDawn({ width, height }, graphite::DawnTextureInfo(texture), view);
    }

    wgpuTextureRelease(texture);

    return view && out->isValid();
}
#else
bool MetalContext::WrapIOSurface(SkiaGPU *, IOSurfaceRef surface, int plane, Format format,
                                 int width, int height, SkiaTexture *out, bool opaque)
{
    MTLPixelFormat pixelFormat;

    switch (format) {
        case kBGRA8_Format:
            pixelFormat = MTLPixelFormatBGRA8Unorm;
            break;
        case kRGBA8_Format:
            pixelFormat = MTLPixelFormatRGBA8Unorm;
            break;
        case kRGBA16F_Format:
            pixelFormat = MTLPixelFormatRGBA16Float;
            break;
        case kR8_Format:
            pixelFormat = MTLPixelFormatR8Unorm;
            break;
        case kRG8_Format:
            pixelFormat = MTLPixelFormatRG8Unorm;
            break;
        case kR16_Format:
            pixelFormat = MTLPixelFormatR16Unorm;
            break;
        case kRG16_Format:
            pixelFormat = MTLPixelFormatRG16Unorm;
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

        descriptor.usage = MTLTextureUsageShaderRead | (opaque ? MTLTextureUsagePixelFormatView : 0);

        id<MTLTexture> texture = [device newTextureWithDescriptor:descriptor
                                                        iosurface:surface
                                                            plane:plane];

        if (!texture) {
            return false;
        }

        if (opaque) {
            /* A view of the same texture, that gives one for its alpha */
            MTLTextureSwizzleChannels channels = MTLTextureSwizzleChannelsMake(
                MTLTextureSwizzleRed, MTLTextureSwizzleGreen, MTLTextureSwizzleBlue,
                MTLTextureSwizzleOne);
            id<MTLTexture> view = [texture newTextureViewWithPixelFormat:pixelFormat
                                                             textureType:MTLTextureType2D
                                                                  levels:NSMakeRange(0, 1)
                                                                  slices:NSMakeRange(0, 1)
                                                                 swizzle:channels];

            /* The view keeps the texture it's one of (there is no ARC here) */
            [texture release];

            if (!view) {
                return false;
            }

            texture = view;
        }

#ifdef NIDIUM_GRAPHITE
        /* Keeps no reference : ReleaseTexture() */
        *out = skgpu::graphite::BackendTextures::MakeMetal({ width, height }, texture);
#else
        GrMtlTextureInfo info;

        /* Takes the reference of "new" */
        info.fTexture.reset((GrMTLHandle)texture);

        *out = GrBackendTextures::MakeMtl(width, height, skgpu::Mipmapped::kNo, info);
#endif
    }

    return out->isValid();
}
#endif

} // namespace Graphics
} // namespace Nidium
