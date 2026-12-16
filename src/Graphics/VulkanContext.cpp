/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/VulkanContext.h"

#include <string.h>
#include <unistd.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include "include/core/SkCanvas.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkMatrix.h"
#include "include/core/SkPaint.h"
#include "include/core/SkSurfaceProps.h"
#include "include/gpu/MutableTextureState.h"
#include "include/gpu/ganesh/GrBackendSemaphore.h"
#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrContextOptions.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/SkImageGanesh.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"
#include "include/gpu/ganesh/vk/GrVkBackendSemaphore.h"
#include "include/gpu/ganesh/vk/GrVkBackendSurface.h"
#include "include/gpu/ganesh/vk/GrVkDirectContext.h"
#include "include/gpu/ganesh/vk/GrVkTypes.h"
#include "include/gpu/vk/VulkanBackendContext.h"
#include "include/gpu/vk/VulkanExtensions.h"
#include "include/gpu/vk/VulkanMutableTextureState.h"
#include "include/gpu/vk/VulkanPreferredFeatures.h"
#include "src/gpu/GpuTypesPriv.h"
#include "src/gpu/vk/VulkanInterface.h"
#include "src/gpu/vk/vulkanmemoryallocator/VulkanMemoryAllocatorPriv.h"

#include "Core/Utils.h"
#include "Interface/FrameTrace.h"

namespace Nidium {
namespace Graphics {

namespace {

/* What Skia asks at least. A device can have more, Skia is told what is enabled */
const uint32_t kVersion = VK_API_VERSION_1_1;
/* What every driver displays, in the order of the bytes of the display */
const VkFormat kFormat = VK_FORMAT_B8G8R8A8_UNORM;
/* Copies the GPU can have to do, before waiting for it */
const size_t kCommands = 3;
/*
    In ns. The display gives an image back at each refresh, unless the window isn't shown : what is waited
    once, then it's asked without waiting until it answers
*/
const uint64_t kDisplayTimeout = 100 * 1000 * 1000;
/* In ns. A display that didn't take a frame is given another one this often, through a new swapchain */
const uint64_t kStalledRetry = 1000ull * 1000 * 1000;
/*
    Over this number, the rectangles of a copy are done as one, of what holds them all. A driver can make a job of the
    GPU of each rectangle (v3dv, the one of the Raspberry Pi : memory asked and mapped for its commands, the job sent
    and waited for, some 11 calls of the kernel each), and a page that changes is some 20 of them : the frame that
    shows one took 20 ms with 32 allowed, 13 with one.
*/
const int kMaxCopies = 4;
/* What the images of the swapchain are for, when Skia draws in them : it wants the three */
const VkImageUsageFlags kDrawnUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT
                                      | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

} // namespace

// {{{ Functions
#define NIDIUM_VK_INSTANCE_FUNCTIONS(X)                                        \
    X(DestroyInstance)                                                         \
    X(EnumeratePhysicalDevices)                                                \
    X(GetPhysicalDeviceProperties)                                             \
    X(GetPhysicalDeviceFeatures2)                                              \
    X(GetPhysicalDeviceQueueFamilyProperties)                                  \
    X(EnumerateDeviceExtensionProperties)                                      \
    X(GetPhysicalDeviceSurfaceSupportKHR)                                      \
    X(GetPhysicalDeviceSurfaceCapabilitiesKHR)                                 \
    X(GetPhysicalDeviceSurfaceFormatsKHR)                                      \
    X(CreateDevice)                                                            \
    X(GetPhysicalDeviceMemoryProperties)                                       \
    X(GetPhysicalDeviceFormatProperties2)                                      \
    X(GetPhysicalDeviceImageFormatProperties2)                                 \
    X(GetDeviceProcAddr)

#define NIDIUM_VK_DEVICE_FUNCTIONS(X)                                          \
    X(DestroyDevice)                                                           \
    X(DeviceWaitIdle)                                                          \
    X(GetDeviceQueue)                                                          \
    X(CreateSwapchainKHR)                                                      \
    X(DestroySwapchainKHR)                                                     \
    X(GetSwapchainImagesKHR)                                                   \
    X(AcquireNextImageKHR)                                                     \
    X(QueuePresentKHR)                                                         \
    X(QueueSubmit)                                                             \
    X(CreateSemaphore)                                                         \
    X(DestroySemaphore)                                                        \
    X(CreateFence)                                                             \
    X(DestroyFence)                                                            \
    X(WaitForFences)                                                           \
    X(ResetFences)                                                             \
    X(CreateCommandPool)                                                       \
    X(DestroyCommandPool)                                                      \
    X(AllocateCommandBuffers)                                                  \
    X(BeginCommandBuffer)                                                      \
    X(EndCommandBuffer)                                                        \
    X(CmdPipelineBarrier)                                                      \
    X(CmdCopyImage)                                                            \
    X(CreateImage)                                                             \
    X(DestroyImage)                                                            \
    X(GetImageMemoryRequirements)                                              \
    X(GetImageSubresourceLayout)                                               \
    X(AllocateMemory)                                                          \
    X(FreeMemory)                                                              \
    X(BindImageMemory)

struct VulkanContext::Functions
{
    PFN_vkGetInstanceProcAddr GetInstanceProcAddr                                   = nullptr;
    PFN_vkCreateInstance CreateInstance                                             = nullptr;
    PFN_vkEnumerateInstanceExtensionProperties EnumerateInstanceExtensionProperties = nullptr;

#define X(name) PFN_vk##name name = nullptr;
    NIDIUM_VK_INSTANCE_FUNCTIONS(X)
    NIDIUM_VK_DEVICE_FUNCTIONS(X)
#undef X
    /* VK_KHR_present_wait : null without it */
    PFN_vkWaitForPresentKHR WaitForPresentKHR = nullptr;
    /* VK_KHR_external_memory_fd, VK_EXT_image_drm_format_modifier : null without them */
    PFN_vkGetMemoryFdKHR GetMemoryFdKHR                                                   = nullptr;
    PFN_vkGetImageDrmFormatModifierPropertiesEXT GetImageDrmFormatModifierPropertiesEXT = nullptr;

    bool loadLibrary()
    {
        GetInstanceProcAddr
            = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());

        if (!GetInstanceProcAddr) {
            return false;
        }

        CreateInstance = reinterpret_cast<PFN_vkCreateInstance>(
            GetInstanceProcAddr(VK_NULL_HANDLE, "vkCreateInstance"));
        EnumerateInstanceExtensionProperties
            = reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties>(
                GetInstanceProcAddr(VK_NULL_HANDLE, "vkEnumerateInstanceExtensionProperties"));

        return CreateInstance && EnumerateInstanceExtensionProperties;
    }

    bool loadInstance(VkInstance instance)
    {
        bool ok = true;

#define X(name)                                                                \
    name = reinterpret_cast<PFN_vk##name>(GetInstanceProcAddr(instance, "vk" #name)); \
    ok   = ok && name;
        NIDIUM_VK_INSTANCE_FUNCTIONS(X)
#undef X

        return ok;
    }

    bool loadDevice(VkDevice device)
    {
        bool ok = true;

#define X(name)                                                                \
    name = reinterpret_cast<PFN_vk##name>(GetDeviceProcAddr(device, "vk" #name)); \
    ok   = ok && name;
        NIDIUM_VK_DEVICE_FUNCTIONS(X)
#undef X

        return ok;
    }
};
// }}}

// {{{ Device
/* What Skia is given. It reads the extensions and the features as long as it has a context */
struct VulkanContext::Device
{
    VkInstance m_Instance             = VK_NULL_HANDLE;
    VkPhysicalDevice m_PhysicalDevice = VK_NULL_HANDLE;
    VkDevice m_Device                 = VK_NULL_HANDLE;
    VkQueue m_Queue                   = VK_NULL_HANDLE;
    uint32_t m_QueueFamily            = 0;

    /* Keeps the structures |m_Features| is chained to */
    skgpu::VulkanPreferredFeatures m_Preferred;
    VkPhysicalDeviceFeatures2 m_Features = {};
    /* Ours, at the end of the chain of m_Features when the device has them */
    VkPhysicalDevicePresentIdFeaturesKHR m_PresentId     = {};
    VkPhysicalDevicePresentWaitFeaturesKHR m_PresentWait = {};
    std::vector<const char *> m_InstanceExtensions;
    std::vector<const char *> m_DeviceExtensions;
    skgpu::VulkanExtensions m_Extensions;
};
// }}}

// {{{ Damage
void VulkanContext::Damage::add(const SkRegion &damage)
{
    if (m_Whole) {
        return;
    }

    m_Region.op(damage, SkRegion::kUnion_Op);

    /* Too many pieces cost more than what they save */
    if (m_Region.computeRegionComplexity() > 256) {
        m_Region.setRect(m_Region.getBounds());
    }
}

void VulkanContext::Damage::addAll()
{
    m_Whole = true;
    m_Region.setEmpty();
}

void VulkanContext::Damage::clear()
{
    m_Whole = false;
    m_Region.setEmpty();
}

SkRegion VulkanContext::Damage::get(int width, int height) const
{
    SkIRect all = SkIRect::MakeWH(width, height);

    if (m_Whole) {
        return SkRegion(all);
    }

    SkRegion region(m_Region);

    region.op(all, SkRegion::kIntersect_Op);

    return region;
}
// }}}

// {{{ Creation
VulkanContext::VulkanContext() = default;

static VulkanContext *g_Context = nullptr;

VulkanContext *VulkanContext::Get()
{
    return g_Context;
}

VulkanContext *VulkanContext::Create(SDL_Window *window, int turn)
{
    std::unique_ptr<VulkanContext> self(new VulkanContext());

    self->m_Window = window;
    self->m_Turn   = turn;
    self->m_Vk     = std::make_unique<Functions>();
    self->m_Device = std::make_unique<Device>();

    if (!self->m_Vk->loadLibrary()) {
        ndm_logf(NDM_LOG_ERROR, "VulkanContext", "Can't load Vulkan : %s", SDL_GetError());
        return nullptr;
    }

    if (!self->createInstance()) {
        return nullptr;
    }

    if (!SDL_Vulkan_CreateSurface(window, self->m_Device->m_Instance, nullptr, &self->m_WindowSurface)) {
        ndm_logf(NDM_LOG_ERROR, "VulkanContext", "Can't display in the window : %s", SDL_GetError());
        return nullptr;
    }

    if (!self->createDevice() || !self->createCommands()) {
        return nullptr;
    }

    g_Context = self.get();

    return self.release();
}

bool VulkanContext::createInstance()
{
    Device &device = *m_Device;
    Uint32 count   = 0;
    char const *const *names = SDL_Vulkan_GetInstanceExtensions(&count);

    if (!names) {
        ndm_logf(NDM_LOG_ERROR, "VulkanContext", "Vulkan can't display in a window : %s", SDL_GetError());
        return false;
    }

    device.m_InstanceExtensions.assign(names, names + count);

    uint32_t available = 0;

    m_Vk->EnumerateInstanceExtensionProperties(nullptr, &available, nullptr);

    std::vector<VkExtensionProperties> extensions(available);

    m_Vk->EnumerateInstanceExtensionProperties(nullptr, &available, extensions.data());
    extensions.resize(available);

    device.m_Preferred.init(kVersion);
    device.m_Preferred.addToInstanceExtensions(extensions.data(), extensions.size(),
                                               device.m_InstanceExtensions);

    VkApplicationInfo application = {};

    application.sType            = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    application.pApplicationName = "nidium";
    application.pEngineName      = "nidium";
    application.apiVersion       = kVersion;

    VkInstanceCreateInfo info = {};

    info.sType                   = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pApplicationInfo        = &application;
    info.enabledExtensionCount   = static_cast<uint32_t>(device.m_InstanceExtensions.size());
    info.ppEnabledExtensionNames = device.m_InstanceExtensions.data();

    VkResult result = m_Vk->CreateInstance(&info, nullptr, &device.m_Instance);

    if (result != VK_SUCCESS || !m_Vk->loadInstance(device.m_Instance)) {
        ndm_logf(NDM_LOG_ERROR, "VulkanContext", "Can't create an instance of Vulkan (%d)", result);
        return false;
    }

    return true;
}

bool VulkanContext::createDevice()
{
    Device &device = *m_Device;
    uint32_t count = 0;

    m_Vk->EnumeratePhysicalDevices(device.m_Instance, &count, nullptr);

    std::vector<VkPhysicalDevice> devices(count);

    m_Vk->EnumeratePhysicalDevices(device.m_Instance, &count, devices.data());
    devices.resize(count);

    /*
        The first one that can draw and display in the window, a GPU rather
        than the CPU (llvmpipe)
    */
    bool found = false, foundCPU = false;
    std::vector<VkExtensionProperties> extensions;
    VkPhysicalDeviceProperties chosen = {};

    for (VkPhysicalDevice candidate : devices) {
        VkPhysicalDeviceProperties properties;

        m_Vk->GetPhysicalDeviceProperties(candidate, &properties);

        bool cpu = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;

        if (properties.apiVersion < kVersion || (found && (cpu || !foundCPU))) {
            continue;
        }

        uint32_t families = 0, available = 0, formats = 0;

        m_Vk->GetPhysicalDeviceQueueFamilyProperties(candidate, &families, nullptr);

        std::vector<VkQueueFamilyProperties> queues(families);

        m_Vk->GetPhysicalDeviceQueueFamilyProperties(candidate, &families, queues.data());

        int family = -1;

        for (uint32_t i = 0; i < families && family == -1; i++) {
            VkBool32 displays = VK_FALSE;

            if ((queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
                && m_Vk->GetPhysicalDeviceSurfaceSupportKHR(candidate, i, m_WindowSurface, &displays) == VK_SUCCESS
                && displays) {
                family = static_cast<int>(i);
            }
        }

        if (family == -1) {
            continue;
        }

        m_Vk->EnumerateDeviceExtensionProperties(candidate, nullptr, &available, nullptr);

        std::vector<VkExtensionProperties> names(available);

        m_Vk->EnumerateDeviceExtensionProperties(candidate, nullptr, &available, names.data());
        names.resize(available);

        bool swapchain = false, format = false;

        for (const VkExtensionProperties &name : names) {
            swapchain = swapchain || strcmp(name.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0;
        }

        m_Vk->GetPhysicalDeviceSurfaceFormatsKHR(candidate, m_WindowSurface, &formats, nullptr);

        std::vector<VkSurfaceFormatKHR> displayed(formats);

        m_Vk->GetPhysicalDeviceSurfaceFormatsKHR(candidate, m_WindowSurface, &formats, displayed.data());

        for (const VkSurfaceFormatKHR &one : displayed) {
            format = format
                     || (one.format == kFormat && one.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR);
        }

        if (!swapchain || !format) {
            continue;
        }

        found                   = true;
        foundCPU                = cpu;
        chosen                  = properties;
        device.m_PhysicalDevice = candidate;
        device.m_QueueFamily    = static_cast<uint32_t>(family);
        extensions              = std::move(names);
    }

    if (!found) {
        ndm_log(NDM_LOG_ERROR, "VulkanContext", "No device of Vulkan 1.1 can display in the window");
        return false;
    }

    /* What Skia can use of what the device has */
    device.m_Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    device.m_Preferred.addFeaturesToQuery(extensions.data(), extensions.size(), device.m_Features);
    m_Vk->GetPhysicalDeviceFeatures2(device.m_PhysicalDevice, &device.m_Features);
    /* Checks each access to a buffer, which costs : only for what isn't trusted (WebGL) */
    device.m_Features.features.robustBufferAccess = VK_FALSE;

    device.m_DeviceExtensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    device.m_Preferred.addFeaturesToEnable(device.m_DeviceExtensions, device.m_Features);

    /* What exporting an image as a dma-buf takes (see SharedImage) */
    const char *const sharing[] = { VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME, VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME,
                                    VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME, VK_EXT_IMAGE_DRM_FORMAT_MODIFIER_EXTENSION_NAME };
    auto has = [&extensions](const char *wanted) {
        for (const VkExtensionProperties &name : extensions) {
            if (strcmp(name.extensionName, wanted) == 0) {
                return true;
            }
        }
        return false;
    };

    m_SharedImages = true;

    for (const char *name : sharing) {
        m_SharedImages = m_SharedImages && has(name);
    }

    if (m_SharedImages) {
        for (const char *name : sharing) {
            device.m_DeviceExtensions.push_back(name);
        }

        if ((m_ForeignQueue = has(VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME))) {
            device.m_DeviceExtensions.push_back(VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME);
        }
    }

    /* To know when the display took a frame (see canPresent()) : asked apart, the chain above is the one of Skia */
    bool presentId = false, presentWait = false;

    for (const VkExtensionProperties &name : extensions) {
        presentId   = presentId || strcmp(name.extensionName, VK_KHR_PRESENT_ID_EXTENSION_NAME) == 0;
        presentWait = presentWait || strcmp(name.extensionName, VK_KHR_PRESENT_WAIT_EXTENSION_NAME) == 0;
    }

    if (presentId && presentWait) {
        VkPhysicalDeviceFeatures2 has = {};

        device.m_PresentId.sType   = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR;
        device.m_PresentId.pNext   = &device.m_PresentWait;
        device.m_PresentWait.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR;
        has.sType                  = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        has.pNext                  = &device.m_PresentId;

        m_Vk->GetPhysicalDeviceFeatures2(device.m_PhysicalDevice, &has);

        if (device.m_PresentId.presentId && device.m_PresentWait.presentWait) {
            VkBaseOutStructure *last = reinterpret_cast<VkBaseOutStructure *>(&device.m_Features);

            while (last->pNext) {
                last = last->pNext;
            }

            last->pNext = reinterpret_cast<VkBaseOutStructure *>(&device.m_PresentId);
            device.m_DeviceExtensions.push_back(VK_KHR_PRESENT_ID_EXTENSION_NAME);
            device.m_DeviceExtensions.push_back(VK_KHR_PRESENT_WAIT_EXTENSION_NAME);
            m_PresentWait = true;
        }
    }

    float priority                = 1;
    VkDeviceQueueCreateInfo queue = {};

    queue.sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue.queueFamilyIndex = device.m_QueueFamily;
    queue.queueCount       = 1;
    queue.pQueuePriorities = &priority;

    VkDeviceCreateInfo info = {};

    info.sType                   = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    info.pNext                   = &device.m_Features;
    info.queueCreateInfoCount    = 1;
    info.pQueueCreateInfos       = &queue;
    info.enabledExtensionCount   = static_cast<uint32_t>(device.m_DeviceExtensions.size());
    info.ppEnabledExtensionNames = device.m_DeviceExtensions.data();

    VkResult result = m_Vk->CreateDevice(device.m_PhysicalDevice, &info, nullptr, &device.m_Device);

    if (result != VK_SUCCESS || !m_Vk->loadDevice(device.m_Device)) {
        ndm_logf(NDM_LOG_ERROR, "VulkanContext", "Can't use %s (%d)", chosen.deviceName, result);
        return false;
    }

    m_Vk->GetDeviceQueue(device.m_Device, device.m_QueueFamily, 0, &device.m_Queue);

    if (m_SharedImages) {
        m_Vk->GetMemoryFdKHR = reinterpret_cast<PFN_vkGetMemoryFdKHR>(
            m_Vk->GetDeviceProcAddr(device.m_Device, "vkGetMemoryFdKHR"));
        m_Vk->GetImageDrmFormatModifierPropertiesEXT = reinterpret_cast<PFN_vkGetImageDrmFormatModifierPropertiesEXT>(
            m_Vk->GetDeviceProcAddr(device.m_Device, "vkGetImageDrmFormatModifierPropertiesEXT"));
        m_SharedImages = m_Vk->GetMemoryFdKHR && m_Vk->GetImageDrmFormatModifierPropertiesEXT;
    }

    if (m_PresentWait) {
        m_Vk->WaitForPresentKHR = reinterpret_cast<PFN_vkWaitForPresentKHR>(
            m_Vk->GetDeviceProcAddr(device.m_Device, "vkWaitForPresentKHR"));
        m_PresentWait = m_Vk->WaitForPresentKHR != nullptr;
    }

    m_MaxImageSize = static_cast<int>(nidium_min(chosen.limits.maxImageDimension2D, 1u << 30));

    ndm_logf(NDM_LOG_INFO, "VulkanContext", "Vulkan device : %s", chosen.deviceName);

    return true;
}

bool VulkanContext::createCommands()
{
    VkDevice device              = m_Device->m_Device;
    VkCommandPoolCreateInfo pool = {};

    pool.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool.queueFamilyIndex = m_Device->m_QueueFamily;

    if (m_Vk->CreateCommandPool(device, &pool, nullptr, &m_Pool) != VK_SUCCESS) {
        return false;
    }

    VkCommandBufferAllocateInfo setup = {};

    setup.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    setup.commandPool        = m_Pool;
    setup.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    setup.commandBufferCount = 1;

    if (m_Vk->AllocateCommandBuffers(device, &setup, &m_Setup) != VK_SUCCESS) {
        return false;
    }

    m_Commands.resize(kCommands);

    for (Commands &commands : m_Commands) {
        VkCommandBufferAllocateInfo buffer = {};
        VkSemaphoreCreateInfo semaphore    = {};
        VkFenceCreateInfo fence            = {};

        buffer.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        buffer.commandPool        = m_Pool;
        buffer.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        buffer.commandBufferCount = 1;
        semaphore.sType           = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        fence.sType               = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        /* Nothing to wait for the first time */
        fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;

        if (m_Vk->AllocateCommandBuffers(device, &buffer, &commands.m_Buffer) != VK_SUCCESS
            || m_Vk->CreateSemaphore(device, &semaphore, nullptr, &commands.m_Acquired) != VK_SUCCESS
            || m_Vk->CreateFence(device, &fence, nullptr, &commands.m_Done) != VK_SUCCESS) {
            return false;
        }
    }

    return true;
}

sk_sp<GrDirectContext> VulkanContext::createGrContext(const GrContextOptions &options)
{
    Device &device           = *m_Device;
    const Functions *vk      = m_Vk.get();
    skgpu::VulkanGetProc get = [vk](const char *name, VkInstance instance, VkDevice of) {
        return of != VK_NULL_HANDLE ? vk->GetDeviceProcAddr(of, name)
                                    : vk->GetInstanceProcAddr(instance, name);
    };

    device.m_Extensions.init(get, device.m_Instance, device.m_PhysicalDevice,
                             static_cast<uint32_t>(device.m_InstanceExtensions.size()),
                             device.m_InstanceExtensions.data(),
                             static_cast<uint32_t>(device.m_DeviceExtensions.size()),
                             device.m_DeviceExtensions.data());

    skgpu::VulkanBackendContext backend;

    backend.fInstance           = device.m_Instance;
    backend.fPhysicalDevice     = device.m_PhysicalDevice;
    backend.fDevice             = device.m_Device;
    backend.fQueue              = device.m_Queue;
    backend.fGraphicsQueueIndex = device.m_QueueFamily;
    backend.fMaxAPIVersion      = kVersion;
    backend.fVkExtensions       = &device.m_Extensions;
    backend.fDeviceFeatures2    = &device.m_Features;
    backend.fGetProc            = get;
    /* Everything is drawn by the thread of the loop */
    backend.fMemoryAllocator
        = skgpu::VulkanMemoryAllocators::Make(backend, skgpu::ThreadSafe::kNo);

    if (!backend.fMemoryAllocator) {
        ndm_log(NDM_LOG_ERROR, "VulkanContext", "Can't create the memory allocator");
        return nullptr;
    }

    return GrDirectContexts::MakeVulkan(backend, options);
}

VulkanContext::~VulkanContext()
{
    if (g_Context == this) {
        g_Context = nullptr;
    }

    m_Surface.reset();

    if (m_Device->m_Device != VK_NULL_HANDLE && m_Vk->DeviceWaitIdle) {
        VkDevice device = m_Device->m_Device;

        m_Vk->DeviceWaitIdle(device);
        this->destroySwapchain();

        for (Commands &commands : m_Commands) {
            m_Vk->DestroySemaphore(device, commands.m_Acquired, nullptr);
            m_Vk->DestroyFence(device, commands.m_Done, nullptr);
        }

        m_Vk->DestroyCommandPool(device, m_Pool, nullptr);
        m_Vk->DestroyDevice(device, nullptr);
    }

    if (m_WindowSurface != VK_NULL_HANDLE) {
        SDL_Vulkan_DestroySurface(m_Device->m_Instance, m_WindowSurface, nullptr);
    }

    if (m_Device->m_Instance != VK_NULL_HANDLE && m_Vk->DestroyInstance) {
        m_Vk->DestroyInstance(m_Device->m_Instance, nullptr);
    }
}
// }}}

// {{{ Shared images
namespace {
/* The bytes are R, G, B, A : what OpenGL ES draws, and DRM_FORMAT_ABGR8888 for who imports them */
const VkFormat kSharedFormat = VK_FORMAT_R8G8B8A8_UNORM;
/* What Skia asks of an image it didn't make */
const VkImageUsageFlags kSharedUsage
    = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

struct SharedHolder
{
    VulkanContext *m_Context;
    VulkanContext::SharedImage m_Shared;
};
} // namespace

bool VulkanContext::createSharedImage(int width, int height, const std::vector<uint64_t> &modifiers,
                                      SharedImage *out)
{
    if (!m_SharedImages || width < 1 || height < 1) {
        return false;
    }

    Device &device = *m_Device;

    /* The layouts this device can make such an image with, export, and that the other side takes */
    VkDrmFormatModifierPropertiesListEXT list = {};
    VkFormatProperties2 properties            = {};

    list.sType       = VK_STRUCTURE_TYPE_DRM_FORMAT_MODIFIER_PROPERTIES_LIST_EXT;
    properties.sType = VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2;
    properties.pNext = &list;

    m_Vk->GetPhysicalDeviceFormatProperties2(device.m_PhysicalDevice, kSharedFormat, &properties);

    std::vector<VkDrmFormatModifierPropertiesEXT> ours(list.drmFormatModifierCount);

    list.pDrmFormatModifierProperties = ours.data();
    m_Vk->GetPhysicalDeviceFormatProperties2(device.m_PhysicalDevice, kSharedFormat, &properties);

    std::vector<uint64_t> usable;

    for (const VkDrmFormatModifierPropertiesEXT &one : ours) {
        bool wanted = false;

        for (uint64_t modifier : modifiers) {
            wanted = wanted || modifier == one.drmFormatModifier;
        }

        if (!wanted || one.drmFormatModifierPlaneCount != 1) {
            continue;
        }

        VkPhysicalDeviceImageDrmFormatModifierInfoEXT layout = {};
        VkPhysicalDeviceExternalImageFormatInfo external     = {};
        VkPhysicalDeviceImageFormatInfo2 info                = {};
        VkExternalImageFormatProperties exported             = {};
        VkImageFormatProperties2 format                      = {};

        layout.sType             = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_DRM_FORMAT_MODIFIER_INFO_EXT;
        layout.drmFormatModifier = one.drmFormatModifier;
        layout.sharingMode       = VK_SHARING_MODE_EXCLUSIVE;
        external.sType           = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO;
        external.pNext           = &layout;
        external.handleType      = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
        info.sType               = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2;
        info.pNext               = &external;
        info.format              = kSharedFormat;
        info.type                = VK_IMAGE_TYPE_2D;
        info.tiling              = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
        info.usage               = kSharedUsage;
        exported.sType           = VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES;
        format.sType             = VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2;
        format.pNext             = &exported;

        if (m_Vk->GetPhysicalDeviceImageFormatProperties2(device.m_PhysicalDevice, &info, &format) == VK_SUCCESS
            && (exported.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT)
            && format.imageFormatProperties.maxExtent.width >= static_cast<uint32_t>(width)
            && format.imageFormatProperties.maxExtent.height >= static_cast<uint32_t>(height)) {
            usable.push_back(one.drmFormatModifier);
        }
    }

    if (usable.empty()) {
        ndm_log(NDM_LOG_ERROR, "VulkanContext", "No layout of memory to share an image with");
        return false;
    }

    VkImageDrmFormatModifierListCreateInfoEXT among = {};
    VkExternalMemoryImageCreateInfo external        = {};
    VkImageCreateInfo create                        = {};

    among.sType                  = VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_LIST_CREATE_INFO_EXT;
    among.drmFormatModifierCount = static_cast<uint32_t>(usable.size());
    among.pDrmFormatModifiers    = usable.data();
    external.sType               = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    external.pNext               = &among;
    external.handleTypes         = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
    create.sType                 = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    create.pNext                 = &external;
    create.imageType             = VK_IMAGE_TYPE_2D;
    create.format                = kSharedFormat;
    create.extent                = { static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1 };
    create.mipLevels             = 1;
    create.arrayLayers           = 1;
    create.samples               = VK_SAMPLE_COUNT_1_BIT;
    create.tiling                = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
    create.usage                 = kSharedUsage;
    create.sharingMode           = VK_SHARING_MODE_EXCLUSIVE;
    create.initialLayout         = VK_IMAGE_LAYOUT_UNDEFINED;

    SharedImage shared;

    shared.m_Width  = width;
    shared.m_Height = height;

    if (m_Vk->CreateImage(device.m_Device, &create, nullptr, &shared.m_Image) != VK_SUCCESS) {
        ndm_logf(NDM_LOG_ERROR, "VulkanContext", "Can't create an image of %dx%d to share", width, height);
        return false;
    }

    VkMemoryRequirements needs;
    VkPhysicalDeviceMemoryProperties memory;

    m_Vk->GetImageMemoryRequirements(device.m_Device, shared.m_Image, &needs);
    m_Vk->GetPhysicalDeviceMemoryProperties(device.m_PhysicalDevice, &memory);

    uint32_t type = UINT32_MAX;

    for (uint32_t i = 0; i < memory.memoryTypeCount && type == UINT32_MAX; i++) {
        if (needs.memoryTypeBits & (1u << i)) {
            type = i;
        }
    }

    VkExportMemoryAllocateInfo exported     = {};
    VkMemoryDedicatedAllocateInfo dedicated = {};
    VkMemoryAllocateInfo allocate           = {};

    exported.sType           = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
    exported.handleTypes     = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
    dedicated.sType          = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
    dedicated.pNext          = &exported;
    dedicated.image          = shared.m_Image;
    allocate.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate.pNext           = &dedicated;
    allocate.allocationSize  = needs.size;
    allocate.memoryTypeIndex = type;

    VkMemoryGetFdInfoKHR get                       = {};
    VkImageDrmFormatModifierPropertiesEXT modifier = {};

    get.sType      = VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR;
    get.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
    modifier.sType = VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_PROPERTIES_EXT;

    if (type == UINT32_MAX
        || m_Vk->AllocateMemory(device.m_Device, &allocate, nullptr, &shared.m_Memory) != VK_SUCCESS
        || m_Vk->BindImageMemory(device.m_Device, shared.m_Image, shared.m_Memory, 0) != VK_SUCCESS
        || (get.memory = shared.m_Memory,
            m_Vk->GetMemoryFdKHR(device.m_Device, &get, &shared.m_Fd) != VK_SUCCESS)
        || m_Vk->GetImageDrmFormatModifierPropertiesEXT(device.m_Device, shared.m_Image, &modifier) != VK_SUCCESS) {
        ndm_logf(NDM_LOG_ERROR, "VulkanContext", "Can't export an image of %dx%d", width, height);
        this->destroySharedImage(&shared);
        return false;
    }

    VkImageSubresource plane = { VK_IMAGE_ASPECT_MEMORY_PLANE_0_BIT_EXT, 0, 0 };
    VkSubresourceLayout where;

    m_Vk->GetImageSubresourceLayout(device.m_Device, shared.m_Image, &plane, &where);

    shared.m_Modifier = modifier.drmFormatModifier;
    shared.m_Offset   = static_cast<uint32_t>(where.offset);
    shared.m_Pitch    = static_cast<uint32_t>(where.rowPitch);

    /*
        The layout Skia reads it with, given once and before anything is
        drawn in it : a change of layout from "undefined" can lose what an
        image has
    */
    VkCommandBufferBeginInfo begin = {};
    VkImageMemoryBarrier barrier   = {};
    VkSubmitInfo submit            = {};

    begin.sType                 = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags                 = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    barrier.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT;
    barrier.oldLayout           = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout           = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image               = shared.m_Image;
    barrier.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    submit.sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount   = 1;
    submit.pCommandBuffers      = &m_Setup;

    /* The one before is done : the device is idle each time one is submitted */
    m_Vk->BeginCommandBuffer(m_Setup, &begin);
    m_Vk->CmdPipelineBarrier(m_Setup, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0,
                             nullptr, 0, nullptr, 1, &barrier);
    m_Vk->EndCommandBuffer(m_Setup);

    if (m_Vk->QueueSubmit(device.m_Queue, 1, &submit, VK_NULL_HANDLE) != VK_SUCCESS) {
        this->destroySharedImage(&shared);
        return false;
    }

    m_Vk->DeviceWaitIdle(device.m_Device);

    *out = shared;

    return true;
}

void VulkanContext::destroySharedImage(SharedImage *shared)
{
    VkDevice device = m_Device->m_Device;

    if (shared->m_Fd >= 0) {
        close(shared->m_Fd);
    }

    if (shared->m_Image != VK_NULL_HANDLE) {
        m_Vk->DestroyImage(device, shared->m_Image, nullptr);
    }

    if (shared->m_Memory != VK_NULL_HANDLE) {
        m_Vk->FreeMemory(device, shared->m_Memory, nullptr);
    }

    *shared = SharedImage();
}

sk_sp<SkImage> VulkanContext::wrapSharedImage(GrDirectContext *gr, const SharedImage &shared, bool bottomUp,
                                              bool opaque, bool straight)
{
    GrVkImageInfo info;

    info.fImage           = shared.m_Image;
    info.fImageTiling     = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
    info.fImageLayout     = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    info.fFormat          = kSharedFormat;
    info.fImageUsageFlags = kSharedUsage;
    info.fSampleCount     = 1;
    info.fLevelCount      = 1;
    /* Written by somebody Vulkan doesn't know : the queue of Skia takes it from them */
    info.fCurrentQueueFamily = m_ForeignQueue ? VK_QUEUE_FAMILY_FOREIGN_EXT : VK_QUEUE_FAMILY_IGNORED;
    info.fSharingMode        = VK_SHARING_MODE_EXCLUSIVE;

    SharedHolder *holder = new SharedHolder{ this, shared };

    /* Called once nothing of Skia, a command of the GPU included, uses the image */
    sk_sp<SkImage> image = SkImages::BorrowTextureFrom(
        gr, GrBackendTextures::MakeVk(shared.m_Width, shared.m_Height, info),
        bottomUp ? kBottomLeft_GrSurfaceOrigin : kTopLeft_GrSurfaceOrigin,
        opaque ? kRGB_888x_SkColorType : kRGBA_8888_SkColorType,
        opaque ? kOpaque_SkAlphaType : (straight ? kUnpremul_SkAlphaType : kPremul_SkAlphaType), nullptr,
        [](void *arg) {
            SharedHolder *self = static_cast<SharedHolder *>(arg);

            /* The process can be ending : the device goes with it */
            if (VulkanContext::Get() == self->m_Context) {
                self->m_Context->destroySharedImage(&self->m_Shared);
            }

            delete self;
        },
        holder);

    if (!image) {
        ndm_logf(NDM_LOG_ERROR, "VulkanContext", "Skia refuses a shared image of %dx%d", shared.m_Width,
                 shared.m_Height);
    }

    return image;
}
// }}}

// {{{ Swapchain
bool VulkanContext::createSwapchain(int width, int height)
{
    VkDevice device = m_Device->m_Device;
    VkSurfaceCapabilitiesKHR can;

    this->destroySwapchain();

    if (m_Vk->GetPhysicalDeviceSurfaceCapabilitiesKHR(m_Device->m_PhysicalDevice, m_WindowSurface, &can)
        != VK_SUCCESS) {
        return false;
    }

    /*
        X11 has the size of the window, and wants that one : it can already be
        another than the one nidium drew. With Wayland the images give their
        size to the window (0xFFFFFFFF).
    */
    VkExtent2D size = can.currentExtent;

    if (size.width == UINT32_MAX) {
        /* |width| and |height| are the ones of the picture */
        bool side = m_Turn == 90 || m_Turn == 270;

        size.width  = static_cast<uint32_t>(side ? height : width);
        size.height = static_cast<uint32_t>(side ? width : height);
    }

    if (size.width == 0 || size.height == 0) {
        /* Minimized */
        return false;
    }

    uint32_t count = nidium_max(can.minImageCount, 3u);

    if (can.maxImageCount != 0) {
        count = nidium_min(count, can.maxImageCount);
    }

    VkSwapchainCreateInfoKHR info = {};

    info.sType            = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    info.surface          = m_WindowSurface;
    info.minImageCount    = count;
    info.imageFormat      = kFormat;
    info.imageColorSpace  = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    info.imageExtent      = size;
    info.imageArrayLayers = 1;
    info.imageUsage       = m_Turn != 0 ? kDrawnUsage : VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.preTransform     = can.currentTransform;
    info.compositeAlpha   = (can.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
                                ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
                                : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    /* Paced by the display, as the swap of OpenGL is. Every driver has it */
    info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    /* The images keep what they have, hidden parts included */
    info.clipped = VK_FALSE;

    VkResult result = m_Vk->CreateSwapchainKHR(device, &info, nullptr, &m_Swapchain);

    if (result != VK_SUCCESS) {
        ndm_logf(NDM_LOG_ERROR, "VulkanContext", "Can't create a swapchain of %ux%u (%d)", size.width,
                 size.height, result);
        m_Swapchain = VK_NULL_HANDLE;
        return false;
    }

    m_Vk->GetSwapchainImagesKHR(device, m_Swapchain, &count, nullptr);

    std::vector<VkImage> images(count);

    m_Vk->GetSwapchainImagesKHR(device, m_Swapchain, &count, images.data());
    m_Images.resize(count);

    for (uint32_t i = 0; i < count; i++) {
        VkSemaphoreCreateInfo semaphore = {};

        semaphore.sType     = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        m_Images[i].m_Image = images[i];

        if (m_Vk->CreateSemaphore(device, &semaphore, nullptr, &m_Images[i].m_Copied) != VK_SUCCESS) {
            this->destroySwapchain();
            return false;
        }
    }

    m_SwapchainWidth  = static_cast<int>(size.width);
    m_SwapchainHeight = static_cast<int>(size.height);
    m_AskedWidth      = width;
    m_AskedHeight     = height;
    m_PresentId       = 0;
    m_AwaitedPresent  = 0;
    m_SwapchainStale  = false;

    return true;
}

void VulkanContext::destroySwapchain()
{
    if (m_Swapchain == VK_NULL_HANDLE) {
        return;
    }

    VkDevice device = m_Device->m_Device;

    m_Vk->DeviceWaitIdle(device);

    GrDirectContext *gr = nullptr;

    for (Image &image : m_Images) {
        if (image.m_Surface) {
            gr = GrAsDirectContext(image.m_Surface->recordingContext());
            image.m_Surface.reset();
        }
    }

    if (gr) {
        /* What Skia made for these images goes before them */
        gr->checkAsyncWorkCompletion();
        gr->purgeUnlockedResources(GrPurgeResourceOptions::kScratchResourcesOnly);
    }

    for (Image &image : m_Images) {
        if (image.m_Copied != VK_NULL_HANDLE) {
            m_Vk->DestroySemaphore(device, image.m_Copied, nullptr);
        }
    }

    m_Images.clear();
    m_Vk->DestroySwapchainKHR(device, m_Swapchain, nullptr);
    m_Swapchain = VK_NULL_HANDLE;
}

bool VulkanContext::acquire(uint32_t *index, VkSemaphore semaphore)
{
    int width = m_Surface->width(), height = m_Surface->height();

    /* Twice : with the swapchain there is, then with a new one if it doesn't fit the window anymore */
    for (int i = 0; i < 2; i++) {
        /* The size that was asked : X11 gives the one of the window, which can be another for a few frames */
        if ((m_Swapchain == VK_NULL_HANDLE || m_SwapchainStale || m_AskedWidth != width
             || m_AskedHeight != height)
            && !this->createSwapchain(width, height)) {
            return false;
        }

        VkResult result = m_Vk->AcquireNextImageKHR(m_Device->m_Device, m_Swapchain,
                                                    m_Stalled || m_NoImage ? 0 : kDisplayTimeout, semaphore,
                                                    VK_NULL_HANDLE, index);

        switch (result) {
            case VK_SUBOPTIMAL_KHR:
                /* Usable, for the last time */
                m_SwapchainStale = true;
                return true;
            case VK_SUCCESS:
                m_NoImage = false;
                return true;
            case VK_ERROR_OUT_OF_DATE_KHR:
                m_SwapchainStale = true;
                break;
            case VK_TIMEOUT:
            case VK_NOT_READY:
                /* Not displayed : what changed is kept, see presentPending() */
                m_NoImage = true;
                return false;
            default:
                ndm_logf(NDM_LOG_ERROR, "VulkanContext", "No image for the window (%d)", result);
                m_SwapchainStale = true;
                return false;
        }
    }

    return false;
}
// }}}

// {{{ Frame
void VulkanContext::addDamage(const SkRegion &damage)
{
    m_Dirty.add(damage);

    for (Image &image : m_Images) {
        image.m_Damage.add(damage);
    }
}

void VulkanContext::damageAll()
{
    m_Dirty.addAll();

    for (Image &image : m_Images) {
        image.m_Damage.addAll();
    }
}

sk_sp<SkSurface> VulkanContext::nextSurface(GrDirectContext *gr, SkRegion *dirty)
{
    int width = 0, height = 0;

    if (!gr || !SDL_GetWindowSizeInPixels(m_Window, &width, &height)) {
        return nullptr;
    }

    if (m_Turn == 90 || m_Turn == 270) {
        std::swap(width, height);
    }

    width  = nidium_max(width, 1);
    height = nidium_max(height, 1);

    if (!m_Surface || m_Surface->width() != width || m_Surface->height() != height) {
        SkSurfaceProps props(0, kUnknown_SkPixelGeometry);
        SkImageInfo info = SkImageInfo::Make(width, height, kBGRA_8888_SkColorType, kPremul_SkAlphaType);

        m_Surface = SkSurfaces::RenderTarget(gr, skgpu::Budgeted::kNo, info, 0, kTopLeft_GrSurfaceOrigin, &props);
        m_Drawn   = false;

        if (!m_Surface) {
            ndm_logf(NDM_LOG_ERROR, "VulkanContext", "Can't create an image of %dx%d", width, height);
            return nullptr;
        }

        this->damageAll();
    }

    m_Presented = false;
    m_Flushed   = false;
    m_Drawn     = true;

    if (dirty) {
        *dirty = m_Dirty.get(width, height);
        /* Drawn by the caller */
        m_Dirty.clear();
    } else {
        /* Drawn without saying where */
        this->damageAll();
    }

    return m_Surface;
}

void VulkanContext::recordCopy(VkCommandBuffer commands, VkImage ours, VkImageLayout layout, const Image &image,
                               const SkRegion &region)
{
    VkImageMemoryBarrier barrier = {};

    /* What Skia drew in our image, which then has the layout a copy wants */
    barrier.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask       = VK_ACCESS_MEMORY_WRITE_BIT;
    barrier.dstAccessMask       = VK_ACCESS_TRANSFER_READ_BIT;
    barrier.oldLayout           = layout;
    barrier.newLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image               = ours;
    barrier.subresourceRange    = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

    m_Vk->CmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
                             nullptr, 0, nullptr, 1, &barrier);

    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.oldLayout     = image.m_Used ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.image         = image.m_Image;

    /* After the semaphore, which is waited for by the transfers */
    m_Vk->CmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
                             nullptr, 0, nullptr, 1, &barrier);

    std::vector<VkImageCopy> copies;
    auto add = [&copies](const SkIRect &rect) {
        VkImageCopy copy = {};

        copy.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        copy.dstSubresource = copy.srcSubresource;
        copy.srcOffset      = { rect.x(), rect.y(), 0 };
        copy.dstOffset      = copy.srcOffset;
        copy.extent         = { static_cast<uint32_t>(rect.width()), static_cast<uint32_t>(rect.height()), 1 };

        copies.push_back(copy);
    };

    for (SkRegion::Iterator it(region); !it.done(); it.next()) {
        add(it.rect());

        if (copies.size() > kMaxCopies) {
            copies.clear();
            add(region.getBounds());
            break;
        }
    }

    if (!copies.empty()) {
        m_Vk->CmdCopyImage(commands, ours, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image.m_Image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(copies.size()), copies.data());
    }

    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = 0;
    barrier.oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout     = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    m_Vk->CmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0,
                             nullptr, 0, nullptr, 1, &barrier);
}

bool VulkanContext::copy(Commands &commands, Image &image, const SkRegion &region)
{
    VkDevice device = m_Device->m_Device;
    GrVkImageInfo ours;
    GrBackendTexture texture
        = SkSurfaces::GetBackendTexture(m_Surface.get(), SkSurfaces::BackendHandleAccess::kFlushRead);

    if (!texture.isValid() || !GrBackendTextures::GetVkImageInfo(texture, &ours)) {
        ndm_log(NDM_LOG_ERROR, "VulkanContext", "The image of the window has no texture");
        return false;
    }

    VkCommandBufferBeginInfo begin = {};

    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    m_Vk->BeginCommandBuffer(commands.m_Buffer, &begin);
    this->recordCopy(commands.m_Buffer, ours.fImage, ours.fImageLayout, image, region);
    m_Vk->EndCommandBuffer(commands.m_Buffer);

    VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo submit        = {};

    submit.sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount   = 1;
    submit.pWaitSemaphores      = &commands.m_Acquired;
    submit.pWaitDstStageMask    = &stage;
    submit.commandBufferCount   = 1;
    submit.pCommandBuffers      = &commands.m_Buffer;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores    = &image.m_Copied;

    m_Vk->ResetFences(device, 1, &commands.m_Done);

    VkResult result = m_Vk->QueueSubmit(m_Device->m_Queue, 1, &submit, commands.m_Done);

    if (result != VK_SUCCESS) {
        ndm_logf(NDM_LOG_ERROR, "VulkanContext", "The GPU refused a frame (%d)", result);
        return false;
    }

    /* Skia has to know : the layout is shared by everything that refers to the image */
    GrBackendTextures::SetVkImageLayout(&texture, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

    return true;
}

bool VulkanContext::copyTurned(GrDirectContext *gr, Commands &commands, Image &image, const SkRegion &region)
{
    if (!image.m_Surface) {
        GrVkImageInfo info;

        info.fImage              = image.m_Image;
        info.fImageTiling        = VK_IMAGE_TILING_OPTIMAL;
        info.fImageLayout        = VK_IMAGE_LAYOUT_UNDEFINED;
        info.fFormat             = kFormat;
        info.fImageUsageFlags    = kDrawnUsage;
        info.fSampleCount        = 1;
        info.fLevelCount         = 1;
        info.fCurrentQueueFamily = m_Device->m_QueueFamily;
        info.fSharingMode        = VK_SHARING_MODE_EXCLUSIVE;

        SkSurfaceProps props(0, kUnknown_SkPixelGeometry);

        image.m_Surface = SkSurfaces::WrapBackendRenderTarget(
            gr, GrBackendRenderTargets::MakeVk(m_SwapchainWidth, m_SwapchainHeight, info), kTopLeft_GrSurfaceOrigin,
            kBGRA_8888_SkColorType, nullptr, &props);

        if (!image.m_Surface) {
            ndm_log(NDM_LOG_ERROR, "VulkanContext", "Skia refuses an image of the swapchain");
            return false;
        }
    }

    GrBackendSemaphore acquired = GrBackendSemaphores::MakeVk(commands.m_Acquired);
    GrBackendSemaphore copied   = GrBackendSemaphores::MakeVk(image.m_Copied);
    SkCanvas *canvas            = image.m_Surface->getCanvas();
    SkScalar width = m_SwapchainWidth, height = m_SwapchainHeight;
    SkMatrix turn;
    SkPaint paint;

    /* The semaphores stay ours */
    image.m_Surface->wait(1, &acquired, false);

    switch (m_Turn) {
        case 90:
            turn.setAll(0, 1, 0, -1, 0, height, 0, 0, 1);
            break;
        case 180:
            turn.setAll(-1, 0, width, 0, -1, height, 0, 0, 1);
            break;
        default:
            turn.setAll(0, -1, width, 1, 0, 0, 0, 0, 1);
            break;
    }

    paint.setBlendMode(SkBlendMode::kSrc);

    auto draw = [&](const SkIRect &rect) {
        SkAutoCanvasRestore restore(canvas, true);

        canvas->setMatrix(turn);
        canvas->clipIRect(rect);
        m_Surface->draw(canvas, 0, 0, SkSamplingOptions(), &paint);
    };

    int rects = 0;

    for (SkRegion::Iterator it(region); !it.done(); it.next()) {
        rects++;
    }

    if (rects > kMaxCopies) {
        draw(region.getBounds());
    } else {
        for (SkRegion::Iterator it(region); !it.done(); it.next()) {
            draw(it.rect());
        }
    }

    GrFlushInfo flush;
    skgpu::MutableTextureState presented
        = skgpu::MutableTextureStates::MakeVulkan(VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, m_Device->m_QueueFamily);

    flush.fNumSemaphores    = 1;
    flush.fSignalSemaphores = &copied;

    if (gr->flush(image.m_Surface.get(), flush, &presented) != GrSemaphoresSubmitted::kYes || !gr->submit()) {
        ndm_log(NDM_LOG_ERROR, "VulkanContext", "The GPU refused a frame");
        return false;
    }

    /* Nothing to do, after what Skia just gave : says when the semaphores can be used again */
    m_Vk->ResetFences(m_Device->m_Device, 1, &commands.m_Done);

    return m_Vk->QueueSubmit(m_Device->m_Queue, 0, nullptr, commands.m_Done) == VK_SUCCESS;
}

bool VulkanContext::canPresent()
{
    /* A window that says it isn't shown : what it's given is for nobody */
    if (SDL_GetWindowFlags(m_Window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED)) {
        return false;
    }

    /*
        One that doesn't say : the display hasn't taken the frame before. It's
        what paces the frames when the window is shown (a refresh at most).
        Not asked to a swapchain this frame replaces (another size).
    */
    if (m_AwaitedPresent != 0 && m_Swapchain != VK_NULL_HANDLE && !m_SwapchainStale
        && m_AskedWidth == m_Surface->width() && m_AskedHeight == m_Surface->height()) {
        VkResult result = m_Vk->WaitForPresentKHR(m_Device->m_Device, m_Swapchain, m_AwaitedPresent,
                                                  m_Stalled ? 0 : kDisplayTimeout);

        if (result == VK_TIMEOUT) {
            uint64_t now = SDL_GetTicksNS();

            if (!m_Stalled) {
                m_Stalled      = true;
                m_StalledSince = now;
            }

            if (now - m_StalledSince < kStalledRetry) {
                return false;
            }

            /*
                The display can have dropped the frame without a word (a
                compositor does when its output is turned off) : nothing
                would ever be presented again. A new swapchain doesn't wait
                for the frames of the one before, and takes this one at once.
            */
            m_StalledSince   = now;
            m_SwapchainStale = true;
            m_AwaitedPresent = 0;

            return true;
        }

        if (result < 0) {
            /* Lost, or out of date : another swapchain */
            m_SwapchainStale = true;
        }

        m_Stalled = false;
    }

    m_AwaitedPresent = 0;

    return true;
}

void VulkanContext::present(GrDirectContext *gr)
{
    if (!m_Surface || m_Presented || !gr) {
        return;
    }

    VkDevice device = m_Device->m_Device;

    /*
        The commands of Skia come before ours in the queue. It isn't asked to
        give the image the layout of a copy : it would do it without knowing
        what comes next, and nothing could then wait for the end of it.
    */
    if (!m_Flushed) {
        gr->flush(m_Surface.get(), GrFlushInfo());
        gr->submit();
        m_Flushed = true;
    }

    if (!this->canPresent()) {
        return;
    }

    Commands &commands = m_Commands[m_NextCommands];
    uint32_t index     = 0;

    /* The copy made with these commands, a few frames ago */
    m_Vk->WaitForFences(device, 1, &commands.m_Done, VK_TRUE, UINT64_MAX);

    if (!this->acquire(&index, commands.m_Acquired)) {
        return;
    }

    Image &image = m_Images[index];
    bool side    = m_Turn == 90 || m_Turn == 270;
    /* X11 : the window can have a size the next frame will have */
    SkRegion region = image.m_Damage.get(nidium_min(side ? m_SwapchainHeight : m_SwapchainWidth, m_Surface->width()),
                                         nidium_min(side ? m_SwapchainWidth : m_SwapchainHeight, m_Surface->height()));

    if (!(m_Turn != 0 ? this->copyTurned(gr, commands, image, region) : this->copy(commands, image, region))) {
        return;
    }

    m_NextCommands = (m_NextCommands + 1) % m_Commands.size();
    image.m_Used   = true;
    image.m_Damage.clear();

    VkPresentInfoKHR present = {};
    VkPresentIdKHR id        = {};
    uint64_t presentId       = m_PresentId + 1;

    if (m_PresentWait) {
        id.sType          = VK_STRUCTURE_TYPE_PRESENT_ID_KHR;
        id.swapchainCount = 1;
        id.pPresentIds    = &presentId;
        present.pNext     = &id;
    }

    present.sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores    = &image.m_Copied;
    present.swapchainCount     = 1;
    present.pSwapchains        = &m_Swapchain;
    present.pImageIndices      = &index;

    VkResult result = m_Vk->QueuePresentKHR(m_Device->m_Queue, &present);

    if (result == VK_SUBOPTIMAL_KHR || result == VK_ERROR_OUT_OF_DATE_KHR) {
        /* The window was resized : the frame that comes with it has another swapchain */
        m_SwapchainStale = true;
    } else if (result != VK_SUCCESS) {
        ndm_logf(NDM_LOG_ERROR, "VulkanContext", "Can't display a frame (%d)", result);
        m_SwapchainStale = true;
    }

    if (m_PresentWait && result >= 0) {
        m_PresentId      = presentId;
        m_AwaitedPresent = presentId;
    }

    Interface::FrameTrace::Count(Interface::FrameTrace::Presents);
    /* m_Surface stays what the window shows : what readPixels() gives */
    m_Presented = true;
}

bool VulkanContext::readPixels(GrDirectContext *gr, uint8_t *pixels, int width, int height)
{
    if (!m_Surface || !gr || width <= 0 || height <= 0) {
        return false;
    }

    return m_Surface->readPixels(
        SkImageInfo::Make(width, height, kRGBA_8888_SkColorType, kPremul_SkAlphaType),
        pixels, static_cast<size_t>(width) * 4, 0, 0);
}
// }}}

} // namespace Graphics
} // namespace Nidium
