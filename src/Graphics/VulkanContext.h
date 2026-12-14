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

    The functions of Vulkan are given by SDL, which loads the library :
    nothing links with it.
*/
class VulkanContext : public WindowRenderer
{
public:
    /* For |window|, created with SDL_WINDOW_VULKAN. Null without a device that can display in it */
    static VulkanContext *Create(SDL_Window *window);
    ~VulkanContext() override;

    /* See WindowRenderer */
    sk_sp<GrDirectContext> createGrContext(const GrContextOptions &options) override;
    sk_sp<SkSurface> nextSurface(GrDirectContext *gr, SkRegion *dirty = nullptr) override;
    void addDamage(const SkRegion &damage) override;
    void damageAll() override;
    void present(GrDirectContext *gr) override;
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
    /* Copies |region| of our image, which has |layout| and gets VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL */
    void recordCopy(VkCommandBuffer commands, VkImage ours, VkImageLayout layout, const Image &image,
                    const SkRegion &region);

    SDL_Window *m_Window = nullptr;
    std::unique_ptr<Functions> m_Vk;
    std::unique_ptr<Device> m_Device;

    VkSurfaceKHR m_WindowSurface = VK_NULL_HANDLE;
    VkSwapchainKHR m_Swapchain   = VK_NULL_HANDLE;
    int m_SwapchainWidth         = 0;
    int m_SwapchainHeight        = 0;
    /* It doesn't fit the window anymore : another one at the next present() */
    bool m_SwapchainStale = false;
    std::vector<Image> m_Images;

    VkCommandPool m_Pool = VK_NULL_HANDLE;
    std::vector<Commands> m_Commands;
    size_t m_NextCommands = 0;

    /* Our image, and what has to be drawn in it */
    sk_sp<SkSurface> m_Surface;
    Damage m_Dirty;
    bool m_Presented = true;
};

} // namespace Graphics
} // namespace Nidium

#endif
