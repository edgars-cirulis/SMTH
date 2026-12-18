#include "VulkanContext.hpp"

#include "VulkanCheck.hpp"
#include "engine/core/Log.hpp"
#include "engine/platform/Window.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace Engine::Gfx {

namespace {

constexpr const char* kApplicationName = "ARKVION";
constexpr const char* kValidationLayer = "VK_LAYER_KHRONOS_validation";
// Compiled pipelines, kept between runs. Next to the executable, like the shaders.
constexpr const char* kPipelineCachePath = "pipeline_cache.bin";
constexpr std::uintmax_t kMaxPipelineCacheBytes = 64ull * 1024 * 1024;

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

bool debugUtilsAvailable()
{
    const auto extensions = enumerate<VkExtensionProperties>(
        "vkEnumerateInstanceExtensionProperties",
        [](std::uint32_t* count, VkExtensionProperties* out) { return vkEnumerateInstanceExtensionProperties(nullptr, count, out); });
    return contains(extensions, VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
}

bool validationLayerAvailable()
{
    const auto layers = enumerate<VkLayerProperties>(
        "vkEnumerateInstanceLayerProperties",
        [](std::uint32_t* count, VkLayerProperties* out) { return vkEnumerateInstanceLayerProperties(count, out); });
    return std::any_of(layers.begin(), layers.end(),
                       [](const VkLayerProperties& layer) { return std::strcmp(layer.layerName, kValidationLayer) == 0; });
}

VkPresentModeKHR choosePresentMode(PresentMode wanted, const std::vector<VkPresentModeKHR>& available)
{
    const auto has = [&](VkPresentModeKHR mode) { return std::find(available.begin(), available.end(), mode) != available.end(); };
    // FIFO is always available; the others fall back towards it.
    if (wanted == PresentMode::Immediate && has(VK_PRESENT_MODE_IMMEDIATE_KHR))
        return VK_PRESENT_MODE_IMMEDIATE_KHR;
    if (wanted != PresentMode::Vsync && has(VK_PRESENT_MODE_MAILBOX_KHR))
        return VK_PRESENT_MODE_MAILBOX_KHR;
    return VK_PRESENT_MODE_FIFO_KHR;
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

VulkanContext::VulkanContext(Platform::Window& window, const GraphicsSettings& settings) : window(window), settings(settings)
{
    createInstance();
    vkCheck(glfwCreateWindowSurface(instance.handle, window.handle(), nullptr, &instance.surface), "glfwCreateWindowSurface");
    pickPhysicalDevice();
    createDevice();
    createPipelineCache();
    createFrameSlots();
    createSwapchain();
}

VulkanContext::~VulkanContext()
{
    // Members release their own handles; only the GPU has to be done with them.
    waitIdle();
    savePipelineCache();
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

    // Names and labels help the graphics debuggers, so they are on in every build
    // where the extension exists. The validation layer is for debug builds only.
    std::vector<const char*> layers;
    const bool debugUtils = debugUtilsAvailable();
    const bool validate = kEnableValidation && debugUtils && validationLayerAvailable();
    if (validate) {
        layers.push_back(kValidationLayer);
        logInfo("Vulkan validation layer enabled");
    }
    if (debugUtils)
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);

    const VkInstanceCreateInfo info{ .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
                                     .pApplicationInfo = &application,
                                     .enabledLayerCount = static_cast<std::uint32_t>(layers.size()),
                                     .ppEnabledLayerNames = layers.data(),
                                     .enabledExtensionCount = static_cast<std::uint32_t>(extensions.size()),
                                     .ppEnabledExtensionNames = extensions.data() };
    vkCheck(vkCreateInstance(&info, nullptr, &instance.handle), "vkCreateInstance");

    if (debugUtils) {
        cmdBeginLabel =
            reinterpret_cast<PFN_vkCmdBeginDebugUtilsLabelEXT>(vkGetInstanceProcAddr(instance.handle, "vkCmdBeginDebugUtilsLabelEXT"));
        cmdEndLabel =
            reinterpret_cast<PFN_vkCmdEndDebugUtilsLabelEXT>(vkGetInstanceProcAddr(instance.handle, "vkCmdEndDebugUtilsLabelEXT"));
        setObjectName =
            reinterpret_cast<PFN_vkSetDebugUtilsObjectNameEXT>(vkGetInstanceProcAddr(instance.handle, "vkSetDebugUtilsObjectNameEXT"));
    }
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
            deviceProperties = properties;
            deviceLimits = properties.limits;
            deviceApiVersion = properties.apiVersion;
            graphicsFamily = family;
            timestampBits = families[family].timestampValidBits;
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

    // Optional features, used when the device has them. Multi-draw needs both
    // of its halves: many draws per call and a first instance in each.
    VkPhysicalDeviceFeatures available{};
    vkGetPhysicalDeviceFeatures(physical, &available);
    multiDrawSupported = available.multiDrawIndirect && available.drawIndirectFirstInstance;
    VkPhysicalDeviceFeatures enabled{};
    enabled.multiDrawIndirect = multiDrawSupported ? VK_TRUE : VK_FALSE;
    enabled.drawIndirectFirstInstance = multiDrawSupported ? VK_TRUE : VK_FALSE;
    enabled.samplerAnisotropy = available.samplerAnisotropy;
    anisotropyLimit = available.samplerAnisotropy ? std::max(1.0f, deviceLimits.maxSamplerAnisotropy) : 1.0f;

    const VkDeviceCreateInfo info{ .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
                                   .pNext = &dynamicRendering,
                                   .queueCreateInfoCount = 1,
                                   .pQueueCreateInfos = &queueInfo,
                                   .enabledExtensionCount = static_cast<std::uint32_t>(extensions.size()),
                                   .ppEnabledExtensionNames = extensions.data(),
                                   .pEnabledFeatures = &enabled };
    vkCheck(vkCreateDevice(physical, &info, nullptr, &logical.handle), "vkCreateDevice");
    vkGetDeviceQueue(device(), graphicsFamily, 0, &graphicsQueue);

    cmdBeginRendering = deviceProc<PFN_vkCmdBeginRendering>(device(), "vkCmdBeginRendering", "vkCmdBeginRenderingKHR");
    cmdEndRendering = deviceProc<PFN_vkCmdEndRendering>(device(), "vkCmdEndRendering", "vkCmdEndRenderingKHR");
    cmdPipelineBarrier2 = deviceProc<PFN_vkCmdPipelineBarrier2>(device(), "vkCmdPipelineBarrier2", "vkCmdPipelineBarrier2KHR");
    cmdWriteTimestamp2 = deviceProc<PFN_vkCmdWriteTimestamp2>(device(), "vkCmdWriteTimestamp2", "vkCmdWriteTimestamp2KHR");

    logInfo("GPU: {} (Vulkan {}.{}.{}), multi-draw {}, anisotropy up to {}x, timestamps {}", physicalName,
            VK_API_VERSION_MAJOR(deviceApiVersion), VK_API_VERSION_MINOR(deviceApiVersion), VK_API_VERSION_PATCH(deviceApiVersion),
            multiDrawSupported ? "on" : "off", anisotropyLimit, timestampBits > 0 ? "on" : "off");
}

void VulkanContext::createPipelineCache()
{
    std::vector<char> data;
    std::error_code error;
    if (std::filesystem::is_regular_file(kPipelineCachePath, error)) {
        const std::uintmax_t size = std::filesystem::file_size(kPipelineCachePath, error);
        if (!error && size > sizeof(VkPipelineCacheHeaderVersionOne) && size <= kMaxPipelineCacheBytes) {
            std::ifstream file(kPipelineCachePath, std::ios::binary);
            data.resize(static_cast<std::size_t>(size));
            file.read(data.data(), static_cast<std::streamsize>(size));
            // Only data written by this very device and driver is of any use.
            bool matches = false;
            if (file) {
                VkPipelineCacheHeaderVersionOne header{};
                std::memcpy(&header, data.data(), sizeof header);
                matches = header.headerSize >= sizeof header && header.headerVersion == VK_PIPELINE_CACHE_HEADER_VERSION_ONE &&
                          header.vendorID == deviceProperties.vendorID && header.deviceID == deviceProperties.deviceID &&
                          std::memcmp(header.pipelineCacheUUID, deviceProperties.pipelineCacheUUID, VK_UUID_SIZE) == 0;
            }
            if (!matches)
                data.clear();
        }
    }

    const VkPipelineCacheCreateInfo info{ .sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO,
                                          .initialDataSize = data.size(),
                                          .pInitialData = data.empty() ? nullptr : data.data() };
    VkPipelineCache cache{};
    vkCheck(vkCreatePipelineCache(device(), &info, nullptr, &cache), "vkCreatePipelineCache");
    cacheHandle = { device(), cache };
}

void VulkanContext::savePipelineCache() const noexcept
{
    // Best effort: a missing cache only makes the next start slower.
    try {
        const VkPipelineCache cache = cacheHandle.get();
        if (!cache)
            return;
        std::size_t size = 0;
        if (vkGetPipelineCacheData(device(), cache, &size, nullptr) != VK_SUCCESS || size == 0 || size > kMaxPipelineCacheBytes)
            return;
        std::vector<char> data(size);
        if (vkGetPipelineCacheData(device(), cache, &size, data.data()) != VK_SUCCESS)
            return;
        // Written beside the target and moved over it, so that a crash cannot leave half a file.
        const std::string temporary = std::string(kPipelineCachePath) + ".tmp";
        {
            std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
            file.write(data.data(), static_cast<std::streamsize>(size));
            if (!file)
                return;
        }
        std::error_code error;
        std::filesystem::rename(temporary, kPipelineCachePath, error);
        if (error)
            std::filesystem::remove(temporary, error);
    } catch (...) {
    }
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
                                         .presentMode = choosePresentMode(settings.presentMode, presentModes),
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
    // Frames finish in order (they share render targets), so this one and every earlier one is done.
    finishedFrames = std::max(finishedFrames, slot.serial);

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
    slot.serial = ++submittedFrames;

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

void VulkanContext::setName(VkObjectType type, std::uint64_t handle, const char* name) const
{
    if (!setObjectName || !handle)
        return;
    const VkDebugUtilsObjectNameInfoEXT info{
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT, .objectType = type, .objectHandle = handle, .pObjectName = name
    };
    setObjectName(device(), &info);
}

void VulkanContext::writeTimestamp(VkCommandBuffer cmd, VkQueryPool pool, std::uint32_t index) const
{
    cmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, pool, index);
}

}  // namespace Engine::Gfx
