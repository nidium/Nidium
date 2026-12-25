/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_vulkancontext_h__
#define graphics_vulkancontext_h__

#include <memory>
#include <vector>

#include "Graphics/WindowRenderer.h"

#include "include/core/SkImage.h"

#include "include/private/gpu/vk/SkiaVulkan.h"

struct SDL_Window;

namespace Nidium {
namespace Graphics {

/*
    The WindowRenderer of a build with NIDIUM_VULKAN : the device, its queue
    and the swapchain of the window.

    Skia doesn't draw in the images of the swapchain but in one of ours, which
    always is what the window shows or is about to. present() copies what
    changed in it to the next image of the swapchain : each one keeps what it
    had (it's created without |clipped|), so it only gets what changed since it
    was used. An image of the swapchain can't be read once it's presented, and
    asking for one can wait for the display : drawing and reading back never
    depend on them.

    A window that isn't displayed gives nothing back, and a driver can wait
    for it without end (Mesa on Wayland, which presents when the compositor
    asks for a frame) : nothing is presented to a window that says it's
    hidden, nor before the display took the frame before (VK_KHR_present_wait,
    where the driver has it). What couldn't be presented is kept, and
    presentPending() says so.

    The functions of Vulkan are given by SDL, which loads the library :
    nothing links with it.

    A window can be shown turned (Create()) : a panel that is mounted on its
    side, without a compositor to turn the picture. Everything is drawn
    upright, in our image : only what goes from it to the swapchain knows.
*/
class VulkanContext : public WindowRenderer
{
public:
    /*
        For |window|, created with SDL_WINDOW_VULKAN. Null without a device
        that can display in it. |turn| : 0, 90, 180 or 270, the degrees the
        picture is turned by in the window, counterclockwise.
    */
    static VulkanContext *Create(SDL_Window *window, int turn = 0);
    /* The one of the window, null before it's created */
    static VulkanContext *Get();

    /*
        Memory of the GPU that something else than Skia draws in (ANGLE, with
        the OpenGL ES of the system) and that Skia has as a texture : an
        image of the device, exported as a dma-buf. What an IOSurface is on
        macOS. Nothing is copied.
    */
    struct SharedImage
    {
        VkImage m_Image         = VK_NULL_HANDLE;
        VkDeviceMemory m_Memory = VK_NULL_HANDLE;
        int m_Width             = 0;
        int m_Height            = 0;
        /* What who imports it has to know : a file descriptor of its own (to close), and where the pixels are */
        int m_Fd            = -1;
        uint64_t m_Modifier = 0;
        uint32_t m_Offset   = 0;
        uint32_t m_Pitch    = 0;
    };

    /* The longest side an image of the device can have */
    int maxImageSize() const
    {
        return m_MaxImageSize;
    }

    /* False on a device that can't export its images */
    bool hasSharedImages() const
    {
        return m_SharedImages;
    }

    /*
        An image of RGBA bytes (DRM_FORMAT_ABGR8888), with one of |modifiers|
        : the layouts of the memory the other one can draw in. False when
        the device has none of them.
    */
    bool createSharedImage(int width, int height, const std::vector<uint64_t> &modifiers, SharedImage *out);

    /*
        The image for Skia, which follows what is drawn in it and owns
        |shared| from now on : it's released once nothing draws with it.
        |bottomUp|, |opaque|, |straight| : see Graphics::SharedImage::image().
    */
    sk_sp<SkImage> wrapSharedImage(GrDirectContext *gr, const SharedImage &shared, bool bottomUp, bool opaque,
                                   bool straight);
    /* One that was never given to Skia */
    void destroySharedImage(SharedImage *shared);
    ~VulkanContext() override;

    /* See WindowRenderer */
    sk_sp<GrDirectContext> createGrContext(const GrContextOptions &options) override;
    sk_sp<SkSurface> nextSurface(GrDirectContext *gr, SkRegion *dirty = nullptr) override;
    void addDamage(const SkRegion &damage) override;
    void damageAll() override;
    void present(GrDirectContext *gr) override;
    bool presentPending() const override
    {
        return m_Surface && m_Drawn && !m_Presented;
    }
    bool readPixels(GrDirectContext *gr, uint8_t *pixels, int width, int height) override;

private:
    struct Functions;
    struct Device;

    /* What changed in our image since another one was like it */
    struct Damage
    {
        SkRegion m_Region;
        /* All of it */
        bool m_Whole = true;

        void add(const SkRegion &damage);
        void addAll();
        void clear();
        SkRegion get(int width, int height) const;
    };

    /* An image of the swapchain */
    struct Image
    {
        VkImage m_Image = VK_NULL_HANDLE;
        /* Signaled once the copy is done : what the display waits for */
        VkSemaphore m_Copied = VK_NULL_HANDLE;
        Damage m_Damage;
        /* Presented once : it has a content, and the layout of a presented image */
        bool m_Used = false;
        /* What Skia draws in it with, when the picture is turned */
        sk_sp<SkSurface> m_Surface;
    };

    /* The commands of a copy. There are a few, used in turn : the GPU can be late */
    struct Commands
    {
        VkCommandBuffer m_Buffer = VK_NULL_HANDLE;
        /* Signaled when the image of the swapchain can be written */
        VkSemaphore m_Acquired = VK_NULL_HANDLE;
        VkFence m_Done         = VK_NULL_HANDLE;
    };

    VulkanContext();

    bool createInstance();
    bool createDevice();
    bool createCommands();
    bool createSwapchain(int width, int height);
    void destroySwapchain();
    bool acquire(uint32_t *index, VkSemaphore semaphore);
    /* The window is displayed, and took what it was given : another image can be presented without waiting for long */
    bool canPresent();
    /* Copies |region| of our image, which has |layout| and gets VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL */
    void recordCopy(VkCommandBuffer commands, VkImage ours, VkImageLayout layout, const Image &image,
                    const SkRegion &region);
    /* Copies |region| with the commands of a copy, or false */
    bool copy(Commands &commands, Image &image, const SkRegion &region);
    /* The same for a picture that is turned : no copy can do it, Skia draws it */
    bool copyTurned(GrDirectContext *gr, Commands &commands, Image &image, const SkRegion &region);

    SDL_Window *m_Window = nullptr;
    int m_Turn           = 0;
    std::unique_ptr<Functions> m_Vk;
    std::unique_ptr<Device> m_Device;

    VkSurfaceKHR m_WindowSurface = VK_NULL_HANDLE;
    VkSwapchainKHR m_Swapchain   = VK_NULL_HANDLE;
    /* The size it has, and the one that was asked (X11 gives the one of the window) */
    int m_SwapchainWidth  = 0;
    int m_SwapchainHeight = 0;
    int m_AskedWidth      = 0;
    int m_AskedHeight     = 0;
    /* The last image presented to it, 0 if none or if the display took it (VK_KHR_present_wait) */
    uint64_t m_PresentId      = 0;
    uint64_t m_AwaitedPresent = 0;
    bool m_PresentWait        = false;
    /*
        The display didn't take the frame before in time (since when), or
        gave no image : it's asked again without waiting
    */
    bool m_Stalled          = false;
    uint64_t m_StalledSince = 0;
    bool m_NoImage          = false;
    /* It doesn't fit the window anymore : another one at the next present() */
    bool m_SwapchainStale = false;
    std::vector<Image> m_Images;

    bool m_SharedImages  = false;
    int m_MaxImageSize   = 4096;
    bool m_ForeignQueue  = false;
    VkCommandPool m_Pool = VK_NULL_HANDLE;
    /* For what is done once (the layout of a shared image) */
    VkCommandBuffer m_Setup = VK_NULL_HANDLE;
    std::vector<Commands> m_Commands;
    size_t m_NextCommands = 0;

    /* Our image, and what has to be drawn in it */
    sk_sp<SkSurface> m_Surface;
    Damage m_Dirty;
    bool m_Presented = true;
    /* Something was drawn in it since it was created, and Skia was told to draw what it has */
    bool m_Drawn   = false;
    bool m_Flushed = false;
};

} // namespace Graphics
} // namespace Nidium

#endif
