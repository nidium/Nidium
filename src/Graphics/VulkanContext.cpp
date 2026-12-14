/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/VulkanContext.h"

#include <string.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include "include/core/SkCanvas.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkSurfaceProps.h"
#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrContextOptions.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"
#include "include/gpu/ganesh/vk/GrVkBackendSurface.h"
#include "include/gpu/ganesh/vk/GrVkDirectContext.h"
#include "include/gpu/ganesh/vk/GrVkTypes.h"
#include "include/gpu/vk/VulkanBackendContext.h"
#include "include/gpu/vk/VulkanExtensions.h"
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
/* Over this number, the rectangles of a copy are done as one */
const int kMaxCopies = 32;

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
    X(CmdCopyImage)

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

VulkanContext *VulkanContext::Create(SDL_Window *window)
{
    std::unique_ptr<VulkanContext> self(new VulkanContext());

    self->m_Window = window;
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

    if (m_PresentWait) {
        m_Vk->WaitForPresentKHR = reinterpret_cast<PFN_vkWaitForPresentKHR>(
            m_Vk->GetDeviceProcAddr(device.m_Device, "vkWaitForPresentKHR"));
        m_PresentWait = m_Vk->WaitForPresentKHR != nullptr;
    }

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
        size.width  = static_cast<uint32_t>(width);
        size.height = static_cast<uint32_t>(height);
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
    info.imageUsage       = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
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

    GrVkImageInfo ours;
    GrBackendTexture texture
        = SkSurfaces::GetBackendTexture(m_Surface.get(), SkSurfaces::BackendHandleAccess::kFlushRead);

    if (!texture.isValid() || !GrBackendTextures::GetVkImageInfo(texture, &ours)) {
        ndm_log(NDM_LOG_ERROR, "VulkanContext", "The image of the window has no texture");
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
    /* X11 : the window can have a size the next frame will have */
    SkRegion region = image.m_Damage.get(nidium_min(m_SwapchainWidth, m_Surface->width()),
                                         nidium_min(m_SwapchainHeight, m_Surface->height()));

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
        return;
    }

    /* Skia has to know : the layout is shared by everything that refers to the image */
    GrBackendTextures::SetVkImageLayout(&texture, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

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

    result = m_Vk->QueuePresentKHR(m_Device->m_Queue, &present);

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
