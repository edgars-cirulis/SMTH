#include "VulkanContext.hpp"

#include "VulkanCheck.hpp"
#include "engine/core/Log.hpp"
#include "engine/platform/Window.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string_view>

namespace Engine::Gfx {

namespace {

constexpr const char* kApplicationName = "CSOS";
constexpr const char* kValidationLayer = "VK_LAYER_KHRONOS_validation";

#if defined(NDEBUG)
constexpr bool kEnableValidation = false;
#else
constexpr bool kEnableValidation = true;
#endif

// Wraps the two-call Vulkan enumeration idiom.
template <typename T, typename Query>
std::vector<T> enumerate(const char* what, Query&& query)
{
    std::uint32_t count = 0;
    vkCheck(query(&count, nullptr), what);
    std::vector<T> items(count);
    vkCheck(query(&count, items.data()), what);
    items.resize(count);
    return items;
}

bool contains(const std::vector<VkExtensionProperties>& extensions, std::string_view name)
{
    return std::any_of(extensions.begin(), extensions.end(),
                       [&](const VkExtensionProperties& extension) { return name == extension.extensionName; });
}

std::vector<VkExtensionProperties> deviceExtensions(VkPhysicalDevice device)
{
    return enumerate<VkExtensionProperties>("vkEnumerateDeviceExtensionProperties", [&](std::uint32_t* count, VkExtensionProperties* out) {
        return vkEnumerateDeviceExtensionProperties(device, nullptr, count, out);
    });
}

bool validationAvailable()
{
    const auto layers = enumerate<VkLayerProperties>(
        "vkEnumerateInstanceLayerProperties",
        [](std::uint32_t* count, VkLayerProperties* out) { return vkEnumerateInstanceLayerProperties(count, out); });
    const auto extensions = enumerate<VkExtensionProperties>(
        "vkEnumerateInstanceExtensionProperties",
        [](std::uint32_t* count, VkExtensionProperties* out) { return vkEnumerateInstanceExtensionProperties(nullptr, count, out); });
    return contains(extensions, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) &&
           std::any_of(layers.begin(), layers.end(),
                       [](const VkLayerProperties& layer) { return std::strcmp(layer.layerName, kValidationLayer) == 0; });
}

VKAPI_ATTR VkBool32 VKAPI_CALL onDebugMessage(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                              VkDebugUtilsMessageTypeFlagsEXT,
                                              const VkDebugUtilsMessengerCallbackDataEXT* data,
                                              void*)
{
    const char* prefix = severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT ? "[VK ERROR]" : "[VK WARN]";
    logInfo("{} {}", prefix, data && data->pMessage ? data->pMessage : "(no message)");
    return VK_FALSE;
}

bool isSuitable(VkPhysicalDevice device, const VkPhysicalDeviceProperties& properties)
{
    if (properties.apiVersion < VK_API_VERSION_1_2)
        return false;

    const auto extensions = deviceExtensions(device);
    if (!contains(extensions, VK_KHR_SWAPCHAIN_EXTENSION_NAME))
        return false;
    if (properties.apiVersion < VK_API_VERSION_1_3 &&
        (!contains(extensions, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME) || !contains(extensions, VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME)))
        return false;

    VkPhysicalDeviceSynchronization2Features synchronization2{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES };
    VkPhysicalDeviceDynamicRenderingFeatures dynamicRendering{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES,
                                                               .pNext = &synchronization2 };
    VkPhysicalDeviceFeatures2 features{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &dynamicRendering };
    vkGetPhysicalDeviceFeatures2(device, &features);

    VkFormatProperties depthProperties{};
    vkGetPhysicalDeviceFormatProperties(device, kDepthFormat, &depthProperties);

    return synchronization2.synchronization2 && dynamicRendering.dynamicRendering &&
           (depthProperties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);
}

template <typename Function>
Function deviceProc(VkDevice device, const char* coreName, const char* khrName)
{
    auto function = reinterpret_cast<Function>(vkGetDeviceProcAddr(device, coreName));
    if (!function)
        function = reinterpret_cast<Function>(vkGetDeviceProcAddr(device, khrName));
    if (!function)
        throw std::runtime_error(std::string("Missing Vulkan device command ") + coreName);
    return function;
}

VkSurfaceFormatKHR chooseSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& formats)
{
    for (const VkFormat wanted : { VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM }) {
        for (const VkSurfaceFormatKHR& format : formats)
            if (format.format == wanted && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
                return format;
    }
    return formats.front();
}

VkCompositeAlphaFlagBitsKHR chooseCompositeAlpha(VkCompositeAlphaFlagsKHR supported)
{
    for (const auto mode : { VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                             VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR }) {
        if (supported & mode)
            return mode;
    }
    throw std::runtime_error("Surface exposes no supported composite-alpha mode");
}

}  // namespace

VulkanContext::InstanceObjects::~InstanceObjects()
{
    if (surface)
        vkDestroySurfaceKHR(handle, surface, nullptr);
    if (messenger) {
        const auto destroy =
            reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(handle, "vkDestroyDebugUtilsMessengerEXT"));
        destroy(handle, messenger, nullptr);
    }
    if (handle)
        vkDestroyInstance(handle, nullptr);
}

VulkanContext::LogicalDevice::~LogicalDevice()
{
    if (handle)
        vkDestroyDevice(handle, nullptr);
}

VulkanContext::VulkanContext(Platform::Window& window) : window(window)
{
    createInstance();
    vkCheck(glfwCreateWindowSurface(instance.handle, window.handle(), nullptr, &instance.surface), "glfwCreateWindowSurface");
    pickPhysicalDevice();
    createDevice();
    createFrameSlots();
    createSwapchain();
}

VulkanContext::~VulkanContext()
{
    // Members release their own handles; only the GPU has to be done with them.
    waitIdle();
}

void VulkanContext::waitIdle() const
{
    vkDeviceWaitIdle(device());
}

bool VulkanContext::colorFormatIsSrgb() const noexcept
{
    return swapchainFormat == VK_FORMAT_B8G8R8A8_SRGB || swapchainFormat == VK_FORMAT_R8G8B8A8_SRGB;
}

void VulkanContext::createInstance()
{
    std::uint32_t loaderVersion = 0;
    vkCheck(vkEnumerateInstanceVersion(&loaderVersion), "vkEnumerateInstanceVersion");
    if (loaderVersion < VK_API_VERSION_1_2)
        throw std::runtime_error("The Vulkan loader is older than 1.2; update the graphics driver");

    const VkApplicationInfo application{ .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                                         .pApplicationName = kApplicationName,
                                         .applicationVersion = VK_MAKE_VERSION(0, 1, 0),
                                         .pEngineName = kApplicationName,
                                         .engineVersion = VK_MAKE_VERSION(0, 1, 0),
                                         .apiVersion = std::min<std::uint32_t>(loaderVersion, VK_API_VERSION_1_3) };

    std::uint32_t count = 0;
    const char** required = glfwGetRequiredInstanceExtensions(&count);
    if (!required)
        throw std::runtime_error("GLFW found no way to create Vulkan surfaces on this system");
    std::vector<const char*> extensions(required, required + count);

    std::vector<const char*> layers;
    const bool validate = kEnableValidation && validationAvailable();
    if (validate) {
        layers.push_back(kValidationLayer);
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    const VkInstanceCreateInfo info{ .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
                                     .pApplicationInfo = &application,
                                     .enabledLayerCount = static_cast<std::uint32_t>(layers.size()),
                                     .ppEnabledLayerNames = layers.data(),
                                     .enabledExtensionCount = static_cast<std::uint32_t>(extensions.size()),
                                     .ppEnabledExtensionNames = extensions.data() };
    vkCheck(vkCreateInstance(&info, nullptr, &instance.handle), "vkCreateInstance");

    if (!validate)
        return;
    const auto createMessenger =
        reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance.handle, "vkCreateDebugUtilsMessengerEXT"));
    const VkDebugUtilsMessengerCreateInfoEXT messenger{ .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
                                                        .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                                                           VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
                                                        .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                                                                       VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                                                       VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
                                                        .pfnUserCallback = onDebugMessage };
    vkCheck(createMessenger(instance.handle, &messenger, nullptr, &instance.messenger), "vkCreateDebugUtilsMessengerEXT");
    cmdBeginLabel =
        reinterpret_cast<PFN_vkCmdBeginDebugUtilsLabelEXT>(vkGetInstanceProcAddr(instance.handle, "vkCmdBeginDebugUtilsLabelEXT"));
    cmdEndLabel = reinterpret_cast<PFN_vkCmdEndDebugUtilsLabelEXT>(vkGetInstanceProcAddr(instance.handle, "vkCmdEndDebugUtilsLabelEXT"));
}

void VulkanContext::pickPhysicalDevice()
{
    const auto devices = enumerate<VkPhysicalDevice>("vkEnumeratePhysicalDevices", [&](std::uint32_t* count, VkPhysicalDevice* out) {
        return vkEnumeratePhysicalDevices(instance.handle, count, out);
    });

    int bestScore = -1;
    for (VkPhysicalDevice candidate : devices) {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(candidate, &properties);
        if (!isSuitable(candidate, properties))
            continue;

        int score = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 1000 : 0;
        score += static_cast<int>(VK_API_VERSION_MAJOR(properties.apiVersion) * 100 + VK_API_VERSION_MINOR(properties.apiVersion) * 10);
        score += static_cast<int>(properties.limits.maxImageDimension2D / 4096);
        if (score <= bestScore)
            continue;

        std::uint32_t familyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(candidate, &familyCount, nullptr);
        std::vector<VkQueueFamilyProperties> families(familyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(candidate, &familyCount, families.data());

        for (std::uint32_t family = 0; family < familyCount; ++family) {
            VkBool32 present = VK_FALSE;
            vkCheck(vkGetPhysicalDeviceSurfaceSupportKHR(candidate, family, instance.surface, &present),
                    "vkGetPhysicalDeviceSurfaceSupportKHR");
            if ((families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0 || !present)
                continue;
            bestScore = score;
            physical = candidate;
            physicalName = properties.deviceName;
            deviceApiVersion = properties.apiVersion;
            graphicsFamily = family;
            break;
        }
    }

    if (!physical)
        throw std::runtime_error(
            "No suitable Vulkan device: needs Vulkan 1.2 with dynamic rendering, synchronization2, D32 depth and a graphics+present queue");
}

void VulkanContext::createDevice()
{
    const float priority = 1.0f;
    const VkDeviceQueueCreateInfo queueInfo{ .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                                             .queueFamilyIndex = graphicsFamily,
                                             .queueCount = 1,
                                             .pQueuePriorities = &priority };

    std::vector<const char*> extensions{ VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    if (deviceApiVersion < VK_API_VERSION_1_3) {
        extensions.push_back(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
        extensions.push_back(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME);
    }

    VkPhysicalDeviceSynchronization2Features synchronization2{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES,
                                                               .synchronization2 = VK_TRUE };
    VkPhysicalDeviceDynamicRenderingFeatures dynamicRendering{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES,
                                                               .pNext = &synchronization2,
                                                               .dynamicRendering = VK_TRUE };

    const VkDeviceCreateInfo info{ .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
                                   .pNext = &dynamicRendering,
                                   .queueCreateInfoCount = 1,
                                   .pQueueCreateInfos = &queueInfo,
                                   .enabledExtensionCount = static_cast<std::uint32_t>(extensions.size()),
                                   .ppEnabledExtensionNames = extensions.data() };
    vkCheck(vkCreateDevice(physical, &info, nullptr, &logical.handle), "vkCreateDevice");
    vkGetDeviceQueue(device(), graphicsFamily, 0, &graphicsQueue);

    cmdBeginRendering = deviceProc<PFN_vkCmdBeginRendering>(device(), "vkCmdBeginRendering", "vkCmdBeginRenderingKHR");
    cmdEndRendering = deviceProc<PFN_vkCmdEndRendering>(device(), "vkCmdEndRendering", "vkCmdEndRenderingKHR");
    cmdPipelineBarrier2 = deviceProc<PFN_vkCmdPipelineBarrier2>(device(), "vkCmdPipelineBarrier2", "vkCmdPipelineBarrier2KHR");

    logInfo("GPU: {} (Vulkan {}.{}.{})", physicalName, VK_API_VERSION_MAJOR(deviceApiVersion), VK_API_VERSION_MINOR(deviceApiVersion),
            VK_API_VERSION_PATCH(deviceApiVersion));
}

void VulkanContext::createFrameSlots()
{
    const VkCommandPoolCreateInfo poolInfo{ .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                            .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
                                            .queueFamilyIndex = graphicsFamily };
    VkCommandPool pool{};
    vkCheck(vkCreateCommandPool(device(), &poolInfo, nullptr, &pool), "vkCreateCommandPool");
    commandPool = { device(), pool };

    for (FrameSlot& slot : slots) {
        const VkCommandBufferAllocateInfo allocation{ .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                                      .commandPool = pool,
                                                      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                                                      .commandBufferCount = 1 };
        vkCheck(vkAllocateCommandBuffers(device(), &allocation, &slot.cmd), "vkAllocateCommandBuffers");

        const VkSemaphoreCreateInfo semaphoreInfo{ .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        VkSemaphore semaphore{};
        vkCheck(vkCreateSemaphore(device(), &semaphoreInfo, nullptr, &semaphore), "vkCreateSemaphore");
        slot.imageAvailable = { device(), semaphore };

        const VkFenceCreateInfo fenceInfo{ .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT };
        VkFence fence{};
        vkCheck(vkCreateFence(device(), &fenceInfo, nullptr, &fence), "vkCreateFence");
        slot.inFlight = { device(), fence };
    }
}

void VulkanContext::createSwapchain()
{
    VkSurfaceCapabilitiesKHR capabilities{};
    vkCheck(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, instance.surface, &capabilities),
            "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");

    const auto formats =
        enumerate<VkSurfaceFormatKHR>("vkGetPhysicalDeviceSurfaceFormatsKHR", [&](std::uint32_t* count, VkSurfaceFormatKHR* out) {
            return vkGetPhysicalDeviceSurfaceFormatsKHR(physical, instance.surface, count, out);
        });
    const auto presentModes =
        enumerate<VkPresentModeKHR>("vkGetPhysicalDeviceSurfacePresentModesKHR", [&](std::uint32_t* count, VkPresentModeKHR* out) {
            return vkGetPhysicalDeviceSurfacePresentModesKHR(physical, instance.surface, count, out);
        });
    if (formats.empty())
        throw std::runtime_error("Surface exposes no swapchain formats");

    swapchainExtent = capabilities.currentExtent;
    if (swapchainExtent.width == UINT32_MAX) {
        const Platform::FramebufferSize size = window.framebufferSize();
        swapchainExtent.width =
            std::clamp(static_cast<std::uint32_t>(size.width), capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
        swapchainExtent.height =
            std::clamp(static_cast<std::uint32_t>(size.height), capabilities.minImageExtent.height, capabilities.maxImageExtent.height);
    }

    std::uint32_t imageCount = capabilities.minImageCount + 1;
    if (capabilities.maxImageCount != 0)
        imageCount = std::min(imageCount, capabilities.maxImageCount);

    // FIFO is always available; MAILBOX is preferred for latency.
    const bool mailbox = std::find(presentModes.begin(), presentModes.end(), VK_PRESENT_MODE_MAILBOX_KHR) != presentModes.end();
    const VkSurfaceFormatKHR format = chooseSurfaceFormat(formats);
    swapchainFormat = format.format;

    // The old objects must go before the surface can take a new swapchain.
    imageViews.clear();
    renderFinished.clear();
    swapchain.reset();

    const VkSwapchainCreateInfoKHR info{ .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
                                         .surface = instance.surface,
                                         .minImageCount = imageCount,
                                         .imageFormat = format.format,
                                         .imageColorSpace = format.colorSpace,
                                         .imageExtent = swapchainExtent,
                                         .imageArrayLayers = 1,
                                         .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                                         .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
                                         .preTransform = capabilities.currentTransform,
                                         .compositeAlpha = chooseCompositeAlpha(capabilities.supportedCompositeAlpha),
                                         .presentMode = mailbox ? VK_PRESENT_MODE_MAILBOX_KHR : VK_PRESENT_MODE_FIFO_KHR,
                                         .clipped = VK_TRUE };
    VkSwapchainKHR handle{};
    vkCheck(vkCreateSwapchainKHR(device(), &info, nullptr, &handle), "vkCreateSwapchainKHR");
    swapchain = { device(), handle };

    images = enumerate<VkImage>("vkGetSwapchainImagesKHR",
                                [&](std::uint32_t* count, VkImage* out) { return vkGetSwapchainImagesKHR(device(), handle, count, out); });
    for (VkImage image : images) {
        imageViews.push_back(createImageView(device(), image, VK_IMAGE_VIEW_TYPE_2D, swapchainFormat,
                                             { .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .levelCount = 1, .layerCount = 1 }));
        const VkSemaphoreCreateInfo semaphoreInfo{ .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        VkSemaphore semaphore{};
        vkCheck(vkCreateSemaphore(device(), &semaphoreInfo, nullptr, &semaphore), "vkCreateSemaphore");
        renderFinished.emplace_back(device(), semaphore);
    }

    // 4x multisampling when both the colour and the depth target support it.
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physical, &properties);
    const VkSampleCountFlags supported = properties.limits.framebufferColorSampleCounts & properties.limits.framebufferDepthSampleCounts;
    samples = (supported & VK_SAMPLE_COUNT_4_BIT) ? VK_SAMPLE_COUNT_4_BIT : VK_SAMPLE_COUNT_1_BIT;

    const VkImageCreateInfo depthInfo{ .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                       .imageType = VK_IMAGE_TYPE_2D,
                                       .format = kDepthFormat,
                                       .extent = { swapchainExtent.width, swapchainExtent.height, 1 },
                                       .mipLevels = 1,
                                       .arrayLayers = 1,
                                       .samples = samples,
                                       .tiling = VK_IMAGE_TILING_OPTIMAL,
                                       .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT };
    depth = Image(deviceRef(), depthInfo, VK_IMAGE_ASPECT_DEPTH_BIT);

    msaaColor = Image();
    if (samples != VK_SAMPLE_COUNT_1_BIT) {
        const VkImageCreateInfo colorInfo{ .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                           .imageType = VK_IMAGE_TYPE_2D,
                                           .format = swapchainFormat,
                                           .extent = { swapchainExtent.width, swapchainExtent.height, 1 },
                                           .mipLevels = 1,
                                           .arrayLayers = 1,
                                           .samples = samples,
                                           .tiling = VK_IMAGE_TILING_OPTIMAL,
                                           .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT };
        msaaColor = Image(deviceRef(), colorInfo, VK_IMAGE_ASPECT_COLOR_BIT);
    }
}

void VulkanContext::updateSwapchain()
{
    if (window.consumeResize())
        swapchainOutdated = true;
    if (!swapchainOutdated || !window.waitWhileMinimized())
        return;

    waitIdle();
    createSwapchain();
    swapchainOutdated = false;
}

std::optional<Frame> VulkanContext::beginFrame()
{
    if (swapchainOutdated)
        return std::nullopt;

    FrameSlot& slot = slots[currentSlot];
    const VkFence fence = slot.inFlight.get();
    vkCheck(vkWaitForFences(device(), 1, &fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");
    slot.retired.clear();

    const VkResult acquired =
        vkAcquireNextImageKHR(device(), swapchain.get(), UINT64_MAX, slot.imageAvailable.get(), VK_NULL_HANDLE, &imageIndex);
    if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
        swapchainOutdated = true;
        return std::nullopt;
    }
    if (acquired == VK_SUBOPTIMAL_KHR)
        swapchainOutdated = true;  // Still usable for this frame.
    else
        vkCheck(acquired, "vkAcquireNextImageKHR");

    const VkCommandBufferBeginInfo begin{ .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                          .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
    vkCheck(vkBeginCommandBuffer(slot.cmd, &begin), "vkBeginCommandBuffer");
    recording = true;
    return Frame{ slot.cmd, currentSlot, images[imageIndex], imageViews[imageIndex].get() };
}

void VulkanContext::endFrame()
{
    FrameSlot& slot = slots[currentSlot];
    vkCheck(vkEndCommandBuffer(slot.cmd), "vkEndCommandBuffer");

    const VkSemaphore wait = slot.imageAvailable.get();
    const VkSemaphore signal = renderFinished[imageIndex].get();
    const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    const VkFence fence = slot.inFlight.get();

    const VkSubmitInfo submit{ .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                               .waitSemaphoreCount = 1,
                               .pWaitSemaphores = &wait,
                               .pWaitDstStageMask = &waitStage,
                               .commandBufferCount = 1,
                               .pCommandBuffers = &slot.cmd,
                               .signalSemaphoreCount = 1,
                               .pSignalSemaphores = &signal };
    // Reset just before the submit that signals it again, so an early return
    // never leaves a fence nobody will signal.
    vkCheck(vkResetFences(device(), 1, &fence), "vkResetFences");
    vkCheck(vkQueueSubmit(graphicsQueue, 1, &submit, fence), "vkQueueSubmit");
    recording = false;

    const VkSwapchainKHR handle = swapchain.get();
    const VkPresentInfoKHR present{ .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
                                    .waitSemaphoreCount = 1,
                                    .pWaitSemaphores = &signal,
                                    .swapchainCount = 1,
                                    .pSwapchains = &handle,
                                    .pImageIndices = &imageIndex };
    const VkResult presented = vkQueuePresentKHR(graphicsQueue, &present);
    if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR)
        swapchainOutdated = true;
    else
        vkCheck(presented, "vkQueuePresentKHR");

    currentSlot = (currentSlot + 1) % kFramesInFlight;
}

void VulkanContext::retire(Buffer&& buffer)
{
    // A slot's list is emptied after its fence is next waited on, which covers
    // every submission up to the one that used it.
    const std::uint32_t slot = recording ? currentSlot : (currentSlot + kFramesInFlight - 1) % kFramesInFlight;
    slots[slot].retired.push_back(std::move(buffer));
}

void VulkanContext::barrier(VkCommandBuffer cmd,
                            std::span<const VkImageMemoryBarrier2> imageBarriers,
                            std::span<const VkMemoryBarrier2> memoryBarriers) const
{
    const VkDependencyInfo dependency{ .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                                       .memoryBarrierCount = static_cast<std::uint32_t>(memoryBarriers.size()),
                                       .pMemoryBarriers = memoryBarriers.data(),
                                       .imageMemoryBarrierCount = static_cast<std::uint32_t>(imageBarriers.size()),
                                       .pImageMemoryBarriers = imageBarriers.data() };
    cmdPipelineBarrier2(cmd, &dependency);
}

void VulkanContext::beginLabel(VkCommandBuffer cmd, const char* name) const
{
    if (!cmdBeginLabel)
        return;
    const VkDebugUtilsLabelEXT label{ .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT, .pLabelName = name };
    cmdBeginLabel(cmd, &label);
}

void VulkanContext::endLabel(VkCommandBuffer cmd) const
{
    if (cmdEndLabel)
        cmdEndLabel(cmd);
}

}  // namespace Engine::Gfx
