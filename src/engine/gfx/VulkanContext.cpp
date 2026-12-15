#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include "VulkanContext.hpp"

#include <atomic>
#include <memory>
#include "VulkanFeaturePolicy.hpp"
#include "VulkanHelpers.hpp"
#include "VulkanImageFormatPolicy.hpp"
#include "engine/core/Log.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>

namespace {

struct DeviceFeatureSupport {
    VkPhysicalDeviceProperties properties{};
    bool hasSwapchain = false;
    bool core11 = false;
    bool core12 = false;
    bool core13 = false;
    bool hasDynamicRenderingExtension = false;
    bool hasSynchronization2Extension = false;
    bool hasShaderDrawParametersExtension = false;
    bool hasDrawIndirectCountExtension = false;
    bool shaderDrawParameters = false;
    bool shaderStorageImageExtendedFormats = false;
    bool dynamicRendering = false;
    bool synchronization2 = false;
    bool drawIndirectCount = false;
    bool multiDrawIndirect = false;
    bool drawIndirectFirstInstance = false;
    bool drawIndirectCountCoreFeature = false;
    bool drawIndirectCountViaExtension = false;
};

DeviceFeatureSupport queryDeviceFeatureSupport(VkPhysicalDevice device, PFN_vkGetPhysicalDeviceFeatures2 getFeatures2)
{
    if (!device)
        throw std::runtime_error("Cannot query Vulkan features for a null physical device");
    if (!getFeatures2)
        throw std::runtime_error(
            "vkGetPhysicalDeviceFeatures2 is unavailable; enable VK_KHR_get_physical_device_properties2 or use a Vulkan 1.1+ instance");

    DeviceFeatureSupport result{};
    vkGetPhysicalDeviceProperties(device, &result.properties);

    uint32_t extensionCount = 0;
    vkCheck(vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr), "vkEnumerateDeviceExtensionProperties(count)");
    std::vector<VkExtensionProperties> extensions(extensionCount);
    if (extensionCount) {
        vkCheck(vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, extensions.data()),
                "vkEnumerateDeviceExtensionProperties");
    }

    const auto hasExtension = [&](const char* name) {
        return std::any_of(extensions.begin(), extensions.end(),
                           [&](const VkExtensionProperties& extension) { return std::strcmp(extension.extensionName, name) == 0; });
    };

    result.hasSwapchain = hasExtension(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    result.hasDynamicRenderingExtension = hasExtension(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
    result.hasSynchronization2Extension = hasExtension(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME);
    result.hasShaderDrawParametersExtension = hasExtension(VK_KHR_SHADER_DRAW_PARAMETERS_EXTENSION_NAME);
    result.hasDrawIndirectCountExtension = hasExtension(VK_KHR_DRAW_INDIRECT_COUNT_EXTENSION_NAME);

    result.core11 = result.properties.apiVersion >= VK_API_VERSION_1_1;
    result.core12 = result.properties.apiVersion >= VK_API_VERSION_1_2;
    result.core13 = result.properties.apiVersion >= VK_API_VERSION_1_3;

    VkPhysicalDeviceShaderDrawParametersFeatures shaderDrawQuery{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DRAW_PARAMETERS_FEATURES };
    VkPhysicalDeviceDynamicRenderingFeaturesKHR dynamicQuery{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES_KHR };
    VkPhysicalDeviceSynchronization2FeaturesKHR sync2Query{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES_KHR };
    VkPhysicalDeviceVulkan12Features vulkan12Query{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };

    // Query only feature structures provided by either the device's core API
    // version or an advertised extension. Every structure is zero-initialized
    // so unsupported/unqueried feature bits can never be mistaken for support.
    void* queryChain = nullptr;
    if (result.core12) {
        vulkan12Query.pNext = queryChain;
        queryChain = &vulkan12Query;
    }
    if (result.core13 || result.hasSynchronization2Extension) {
        sync2Query.pNext = queryChain;
        queryChain = &sync2Query;
    }
    if (result.core13 || result.hasDynamicRenderingExtension) {
        dynamicQuery.pNext = queryChain;
        queryChain = &dynamicQuery;
    }
    if (result.core11 || result.hasShaderDrawParametersExtension) {
        shaderDrawQuery.pNext = queryChain;
        queryChain = &shaderDrawQuery;
    }

    VkPhysicalDeviceFeatures2 supported{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    supported.pNext = queryChain;
    getFeatures2(device, &supported);

    result.multiDrawIndirect = supported.features.multiDrawIndirect == VK_TRUE;
    result.drawIndirectFirstInstance = supported.features.drawIndirectFirstInstance == VK_TRUE;
    result.shaderStorageImageExtendedFormats = supported.features.shaderStorageImageExtendedFormats == VK_TRUE;
    result.shaderDrawParameters =
        (result.core11 || result.hasShaderDrawParametersExtension) && shaderDrawQuery.shaderDrawParameters == VK_TRUE;
    result.dynamicRendering = (result.core13 || result.hasDynamicRenderingExtension) && dynamicQuery.dynamicRendering == VK_TRUE;
    result.synchronization2 = (result.core13 || result.hasSynchronization2Extension) && sync2Query.synchronization2 == VK_TRUE;

    // VK_KHR_draw_indirect_count implicitly enables its functionality when
    // the extension is enabled. In core Vulkan 1.2+, the equivalent feature
    // bit must be queried and explicitly enabled when using the core path.
    const auto indirectCountPath = VulkanFeaturePolicy::chooseDrawIndirectCountPath(result.core12, result.hasDrawIndirectCountExtension,
                                                                                    vulkan12Query.drawIndirectCount == VK_TRUE);
    result.drawIndirectCount = indirectCountPath.supported;
    result.drawIndirectCountViaExtension = indirectCountPath.useExtension;
    result.drawIndirectCountCoreFeature = indirectCountPath.enableCoreFeature;

    return result;
}

const char* formatName(VkFormat format)
{
    switch (format) {
        case VK_FORMAT_D32_SFLOAT:
            return "D32_SFLOAT";
        case VK_FORMAT_D32_SFLOAT_S8_UINT:
            return "D32_SFLOAT_S8_UINT";
        case VK_FORMAT_D24_UNORM_S8_UINT:
            return "D24_UNORM_S8_UINT";
        case VK_FORMAT_R16_SFLOAT:
            return "R16_SFLOAT";
        case VK_FORMAT_R32_SFLOAT:
            return "R32_SFLOAT";
        default:
            return "unknown VkFormat";
    }
}

bool supportsOptimalImage2D(VkPhysicalDevice device,
                            VkFormat format,
                            VkImageUsageFlags usage,
                            VkExtent2D extent,
                            VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT,
                            VkImageFormatProperties* propertiesOut = nullptr)
{
    VkImageFormatProperties properties{};
    const VkResult result =
        vkGetPhysicalDeviceImageFormatProperties(device, format, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL, usage, 0, &properties);
    if (result != VK_SUCCESS)
        return false;

    if (extent.width == 0 || extent.height == 0 || properties.maxExtent.width < extent.width ||
        properties.maxExtent.height < extent.height || properties.maxExtent.depth < 1 || properties.maxMipLevels < 1 ||
        properties.maxArrayLayers < 1 || (properties.sampleCounts & samples) == 0)
        return false;

    if (propertiesOut)
        *propertiesOut = properties;
    return true;
}

bool hasOptimalFormatFeatures(VkPhysicalDevice device, VkFormat format, VkFormatFeatureFlags required)
{
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(device, format, &properties);
    return (properties.optimalTilingFeatures & required) == required;
}

}  // namespace

// Accessors used by RenderGraph. These refer to the swapchain image acquired
// for the frame currently being recorded.
VkImage VulkanContext::currentSwapchainImage() const
{
    return acquiredImage < swapImages.size() ? swapImages[acquiredImage] : VK_NULL_HANDLE;
}

VkImageView VulkanContext::currentSwapchainImageView() const
{
    return acquiredImage < swapViews.size() ? swapViews[acquiredImage] : VK_NULL_HANDLE;
}

VkImageLayout* VulkanContext::currentSwapchainImageLayoutPtr()
{
    return acquiredImage < swapImageLayouts.size() ? &swapImageLayouts[acquiredImage] : nullptr;
}

VkImageLayout VulkanContext::currentSwapchainImageLayout() const
{
    return acquiredImage < swapImageLayouts.size() ? swapImageLayouts[acquiredImage] : VK_IMAGE_LAYOUT_UNDEFINED;
}

VkImage VulkanContext::depthImage() const
{
    return acquiredImage < depthResources.size() ? depthResources[acquiredImage].image : VK_NULL_HANDLE;
}

VkImageView VulkanContext::depthView() const
{
    return acquiredImage < depthResources.size() ? depthResources[acquiredImage].view : VK_NULL_HANDLE;
}

VkImageView VulkanContext::depthSampleView() const
{
    return acquiredImage < depthResources.size() ? depthResources[acquiredImage].sampledView : VK_NULL_HANDLE;
}

VkImageLayout* VulkanContext::depthImageLayoutPtr()
{
    return acquiredImage < depthResources.size() ? &depthResources[acquiredImage].layout : nullptr;
}

VkImageLayout VulkanContext::depthImageLayout() const
{
    return acquiredImage < depthResources.size() ? depthResources[acquiredImage].layout : VK_IMAGE_LAYOUT_UNDEFINED;
}

void VulkanContext::beginRendering(VkCommandBuffer cmd, const VkRenderingInfoKHR& info) const
{
    if (!useDynamicRendering || !pfnCmdBeginRendering)
        throw std::runtime_error("beginRendering called but dynamic rendering is unavailable");
    pfnCmdBeginRendering(cmd, &info);
}

void VulkanContext::endRendering(VkCommandBuffer cmd) const
{
    if (!useDynamicRendering || !pfnCmdEndRendering)
        throw std::runtime_error("endRendering called but dynamic rendering is unavailable");
    pfnCmdEndRendering(cmd);
}

void VulkanContext::initWindow(int w, int h, const char* title)
{
    if (!glfwInit())
        throw std::runtime_error("glfwInit failed");
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    win = glfwCreateWindow(w, h, title, nullptr, nullptr);
    if (!win)
        throw std::runtime_error("glfwCreateWindow failed");

    glfwSetWindowUserPointer(win, this);
    glfwSetFramebufferSizeCallback(win, [](GLFWwindow* w, int, int) {
        auto* self = reinterpret_cast<VulkanContext*>(glfwGetWindowUserPointer(w));
        if (self)
            self->requestSwapchainRebuild();
    });
}

bool VulkanContext::shouldClose() const
{
    return glfwWindowShouldClose(win);
}
void VulkanContext::pollEvents() const
{
    glfwPollEvents();
}
void VulkanContext::deviceWaitIdle() const
{
    if (dev)
        vkDeviceWaitIdle(dev);
}

void VulkanContext::initVulkan()
{
    createInstance();

    createSurface();

    pickPhysicalDevice();
    createDevice();
    loadDeviceFunctionPointers();

    createOrResizeSwapchain();
    createCommands();
    createSync();
}

void VulkanContext::requestSwapchainRebuild()
{
    framebufferResized = true;
}

void VulkanContext::recreateSwapchain()
{
    framebufferResized = false;

    int w = 0, h = 0;
    glfwGetFramebufferSize(win, &w, &h);
    while (w == 0 || h == 0) {
        glfwWaitEvents();
        glfwGetFramebufferSize(win, &w, &h);
    }

    vkDeviceWaitIdle(dev);
    cleanupSwapchain();
    createOrResizeSwapchain();
    swapchainGen++;
}

void VulkanContext::createOrResizeSwapchain()
{
    createSwapchain();
    createDepthResources();
    if (!useDynamicRendering) {
        createRenderPass();
        createFramebuffers();
    }
}

void VulkanContext::createSurface()
{
    vkCheck((VkResult)glfwCreateWindowSurface(inst, win, nullptr, &surf), "glfwCreateWindowSurface");
}

void VulkanContext::shutdown()
{
    if (dev)
        vkDeviceWaitIdle(dev);

    for (uint32_t i = 0; i < MAX_FRAMES; ++i)
        frameDeletion[i].flush();
    deviceDeletion.flush();

    if (dev) {
        for (auto& image : transientImagesFree) {
            if (image.sampledView && image.sampledView != image.view)
                vkDestroyImageView(dev, image.sampledView, nullptr);
            if (image.view)
                vkDestroyImageView(dev, image.view, nullptr);
            if (image.image)
                vkDestroyImage(dev, image.image, nullptr);
            if (image.memory)
                vkFreeMemory(dev, image.memory, nullptr);
        }
        transientImagesFree.clear();

        for (uint32_t i = 0; i < MAX_FRAMES; ++i) {
            for (auto& image : transientImagesInFlight[i]) {
                if (image.sampledView && image.sampledView != image.view)
                    vkDestroyImageView(dev, image.sampledView, nullptr);
                if (image.view)
                    vkDestroyImageView(dev, image.view, nullptr);
                if (image.image)
                    vkDestroyImage(dev, image.image, nullptr);
                if (image.memory)
                    vkFreeMemory(dev, image.memory, nullptr);
            }
            transientImagesInFlight[i].clear();
        }

        for (auto& buffer : transientBuffersFree) {
            if (buffer.buffer)
                vkDestroyBuffer(dev, buffer.buffer, nullptr);
            if (buffer.memory)
                vkFreeMemory(dev, buffer.memory, nullptr);
        }
        transientBuffersFree.clear();

        for (uint32_t i = 0; i < MAX_FRAMES; ++i) {
            for (auto& buffer : transientBuffersInFlight[i]) {
                if (buffer.buffer)
                    vkDestroyBuffer(dev, buffer.buffer, nullptr);
                if (buffer.memory)
                    vkFreeMemory(dev, buffer.memory, nullptr);
            }
            transientBuffersInFlight[i].clear();
        }

        cleanupSwapchain();

        for (uint32_t i = 0; i < MAX_FRAMES; ++i) {
            if (imageAvailable[i]) {
                vkDestroySemaphore(dev, imageAvailable[i], nullptr);
                imageAvailable[i] = VK_NULL_HANDLE;
            }
            if (inFlight[i]) {
                vkDestroyFence(dev, inFlight[i], nullptr);
                inFlight[i] = VK_NULL_HANDLE;
            }
        }

        if (cmdPool) {
            vkDestroyCommandPool(dev, cmdPool, nullptr);
            cmdPool = VK_NULL_HANDLE;
        }

        vkDestroyDevice(dev, nullptr);
        dev = VK_NULL_HANDLE;
    }

    if (surf && inst) {
        vkDestroySurfaceKHR(inst, surf, nullptr);
        surf = VK_NULL_HANDLE;
    }

    if (debugMessenger && pfnDestroyDebugUtilsMessenger && inst) {
        pfnDestroyDebugUtilsMessenger(inst, debugMessenger, nullptr);
        debugMessenger = VK_NULL_HANDLE;
    }

    if (inst) {
        vkDestroyInstance(inst, nullptr);
        inst = VK_NULL_HANDLE;
    }

    if (win) {
        glfwDestroyWindow(win);
        win = nullptr;
        glfwTerminate();
    }
}

void VulkanContext::cleanupSwapchain()
{
    if (dev) {
        for (const VkFramebuffer framebuffer : framebuffers) {
            if (framebuffer)
                vkDestroyFramebuffer(dev, framebuffer, nullptr);
        }
    }
    framebuffers.clear();

    if (rp && dev) {
        vkDestroyRenderPass(dev, rp, nullptr);
        rp = VK_NULL_HANDLE;
    }

    if (dev) {
        for (auto& depth : depthResources) {
            if (depth.sampledView && depth.sampledView != depth.view)
                vkDestroyImageView(dev, depth.sampledView, nullptr);
            if (depth.view)
                vkDestroyImageView(dev, depth.view, nullptr);
            if (depth.image)
                vkDestroyImage(dev, depth.image, nullptr);
            if (depth.memory)
                vkFreeMemory(dev, depth.memory, nullptr);
            depth = {};
        }
    }
    depthResources.clear();
    depthFmt = VK_FORMAT_UNDEFINED;

    if (dev) {
        for (const VkImageView view : swapViews) {
            if (view)
                vkDestroyImageView(dev, view, nullptr);
        }
    }
    swapViews.clear();
    swapImages.clear();
    swapImageLayouts.clear();

    if (dev) {
        for (const VkSemaphore semaphore : renderFinished) {
            if (semaphore)
                vkDestroySemaphore(dev, semaphore, nullptr);
        }
    }
    renderFinished.clear();
    imagesInFlight.clear();

    if (swap && dev) {
        vkDestroySwapchainKHR(dev, swap, nullptr);
        swap = VK_NULL_HANDLE;
    }
}

void VulkanContext::createInstance()
{
    validationEnabled = false;
#if !defined(NDEBUG)
    validationEnabled = true;
#endif

    auto hasInstanceLayer = [](const char* name) -> bool {
        uint32_t count = 0;
        if (vkEnumerateInstanceLayerProperties(&count, nullptr) != VK_SUCCESS || count == 0)
            return false;
        std::vector<VkLayerProperties> props(count);
        if (vkEnumerateInstanceLayerProperties(&count, props.data()) != VK_SUCCESS)
            return false;
        for (const auto& p : props)
            if (std::strcmp(p.layerName, name) == 0)
                return true;
        return false;
    };

    auto hasInstanceExtension = [](const char* name) -> bool {
        uint32_t count = 0;
        if (vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr) != VK_SUCCESS || count == 0)
            return false;
        std::vector<VkExtensionProperties> props(count);
        if (vkEnumerateInstanceExtensionProperties(nullptr, &count, props.data()) != VK_SUCCESS)
            return false;
        for (const auto& p : props)
            if (std::strcmp(p.extensionName, name) == 0)
                return true;
        return false;
    };

    uint32_t instanceApi = VK_API_VERSION_1_0;
#if defined(VK_VERSION_1_1)
    vkEnumerateInstanceVersion(&instanceApi);
#endif
    const uint32_t wantedApi = VK_API_VERSION_1_3;

    CFGC_LOGF("Vulkan loader API: %u.%u.%u (requesting %u.%u.%u)", VK_VERSION_MAJOR(instanceApi), VK_VERSION_MINOR(instanceApi),
              VK_VERSION_PATCH(instanceApi), VK_VERSION_MAJOR(wantedApi), VK_VERSION_MINOR(wantedApi), VK_VERSION_PATCH(wantedApi));
    const uint32_t apiVersion = std::min(instanceApi, wantedApi);
    instanceApiVersion = apiVersion;

    VkApplicationInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    ai.pApplicationName = "CSLike";
    ai.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    ai.pEngineName = "CSLike";
    ai.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    ai.apiVersion = apiVersion;

    uint32_t extCount = 0;
    const char** exts = glfwGetRequiredInstanceExtensions(&extCount);
    std::vector<const char*> extensions(exts, exts + extCount);

    // vkGetPhysicalDeviceFeatures2 is core in Vulkan 1.1. On a Vulkan 1.0
    // instance, explicitly enable its KHR instance-extension entry point.
    const bool properties2ExtensionEnabled =
        apiVersion < VK_API_VERSION_1_1 && hasInstanceExtension(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);
    if (properties2ExtensionEnabled)
        extensions.push_back(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);

    std::vector<const char*> layers;
    if (validationEnabled) {
        const bool hasLayer = hasInstanceLayer("VK_LAYER_KHRONOS_validation");
        const bool hasDebugUtils = hasInstanceExtension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        if (hasLayer && hasDebugUtils) {
            layers.push_back("VK_LAYER_KHRONOS_validation");
            extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        } else {
            validationEnabled = false;
        }
    }

    VkInstanceCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &ai;
    ici.enabledLayerCount = (uint32_t)layers.size();
    ici.ppEnabledLayerNames = layers.empty() ? nullptr : layers.data();
    ici.enabledExtensionCount = (uint32_t)extensions.size();
    ici.ppEnabledExtensionNames = extensions.data();

    vkCheck(vkCreateInstance(&ici, nullptr, &inst), "vkCreateInstance");

    if (instanceApiVersion >= VK_API_VERSION_1_1) {
        pfnGetPhysicalDeviceFeatures2 =
            reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2>(vkGetInstanceProcAddr(inst, "vkGetPhysicalDeviceFeatures2"));
    }
    if (!pfnGetPhysicalDeviceFeatures2 && (instanceApiVersion >= VK_API_VERSION_1_1 || properties2ExtensionEnabled)) {
        pfnGetPhysicalDeviceFeatures2 =
            reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2>(vkGetInstanceProcAddr(inst, "vkGetPhysicalDeviceFeatures2KHR"));
    }
    if (!pfnGetPhysicalDeviceFeatures2) {
        throw std::runtime_error("Physical-device feature queries require Vulkan 1.1 or VK_KHR_get_physical_device_properties2");
    }

    pfnCreateDebugUtilsMessenger = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(inst, "vkCreateDebugUtilsMessengerEXT");
    pfnDestroyDebugUtilsMessenger = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(inst, "vkDestroyDebugUtilsMessengerEXT");
    pfnCmdBeginLabel = (PFN_vkCmdBeginDebugUtilsLabelEXT)vkGetInstanceProcAddr(inst, "vkCmdBeginDebugUtilsLabelEXT");
    pfnCmdEndLabel = (PFN_vkCmdEndDebugUtilsLabelEXT)vkGetInstanceProcAddr(inst, "vkCmdEndDebugUtilsLabelEXT");
    pfnSetObjectName = (PFN_vkSetDebugUtilsObjectNameEXT)vkGetInstanceProcAddr(inst, "vkSetDebugUtilsObjectNameEXT");

    if (validationEnabled && pfnCreateDebugUtilsMessenger && pfnDestroyDebugUtilsMessenger) {
        VkDebugUtilsMessengerCreateInfoEXT mci{ VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT };
        mci.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        mci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                          VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        mci.pfnUserCallback = [](VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT,
                                 const VkDebugUtilsMessengerCallbackDataEXT* cb, void*) -> VkBool32 {
            const char* pfx = (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ? "[VK ERROR]" : "[VK WARN]";
            CFGC_LOGF("%s %s", pfx, cb && cb->pMessage ? cb->pMessage : "(no message)");
            return VK_FALSE;
        };
        vkCheck(pfnCreateDebugUtilsMessenger(inst, &mci, nullptr, &debugMessenger), "vkCreateDebugUtilsMessengerEXT");
    }
}

void VulkanContext::pickPhysicalDevice()
{
    uint32_t count = 0;
    vkCheck(vkEnumeratePhysicalDevices(inst, &count, nullptr), "vkEnumeratePhysicalDevices(count)");
    if (!count)
        throw std::runtime_error("No Vulkan physical devices were found");

    std::vector<VkPhysicalDevice> devices(count);
    vkCheck(vkEnumeratePhysicalDevices(inst, &count, devices.data()), "vkEnumeratePhysicalDevices");

    VkPhysicalDevice best = VK_NULL_HANDLE;
    uint32_t bestFamily = 0;
    int bestScore = -1;

    for (VkPhysicalDevice device : devices) {
        const DeviceFeatureSupport caps = queryDeviceFeatureSupport(device, pfnGetPhysicalDeviceFeatures2);
        if (!caps.hasSwapchain || !caps.dynamicRendering)
            continue;

        uint32_t queueCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &queueCount, nullptr);
        std::vector<VkQueueFamilyProperties> queueProperties(queueCount);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &queueCount, queueProperties.data());

        for (uint32_t family = 0; family < queueCount; ++family) {
            VkBool32 present = VK_FALSE;
            vkCheck(vkGetPhysicalDeviceSurfaceSupportKHR(device, family, surf, &present), "vkGetPhysicalDeviceSurfaceSupportKHR");
            if ((queueProperties[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0 || !present)
                continue;

            int score = 0;
            if (caps.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
                score += 1000;
            score += int(VK_VERSION_MAJOR(caps.properties.apiVersion) * 100 + VK_VERSION_MINOR(caps.properties.apiVersion) * 10);
            score += int(caps.properties.limits.maxImageDimension2D / 4096);
            if (caps.synchronization2)
                score += 15;
            if (VulkanFeaturePolicy::supportsGpuDrivenIndirect(caps.drawIndirectCount, caps.multiDrawIndirect,
                                                               caps.drawIndirectFirstInstance))
                score += 40;

            if (score > bestScore) {
                bestScore = score;
                best = device;
                bestFamily = family;
            }
            break;
        }
    }

    if (!best) {
        throw std::runtime_error(
            "No suitable Vulkan device found (requires VK_KHR_swapchain, a graphics+present queue, and dynamicRendering support)");
    }

    phys = best;
    gfxFamily = bestFamily;
}

void VulkanContext::createDevice()
{
    const DeviceFeatureSupport caps = queryDeviceFeatureSupport(phys, pfnGetPhysicalDeviceFeatures2);
    if (!caps.hasSwapchain)
        throw std::runtime_error("Selected Vulkan device does not support VK_KHR_swapchain");
    if (!caps.dynamicRendering)
        throw std::runtime_error("Selected Vulkan device does not support the dynamicRendering feature required by the renderer");

    useDynamicRendering = caps.dynamicRendering;
    useSync2 = caps.synchronization2;
    shaderDrawParametersSupported = caps.shaderDrawParameters;
    storageImageExtendedFormatsSupported = caps.shaderStorageImageExtendedFormats;
    indirectCountSupported = caps.drawIndirectCount;
    multiDrawIndirectSupported = caps.multiDrawIndirect;
    drawIndirectFirstInstanceSupported = caps.drawIndirectFirstInstance;
    gpuDrivenIndirectSupported = VulkanFeaturePolicy::supportsGpuDrivenIndirect(indirectCountSupported, multiDrawIndirectSupported,
                                                                                drawIndirectFirstInstanceSupported);
    maxDrawIndirectCountLimit = std::max(1u, caps.properties.limits.maxDrawIndirectCount);
    indirectCountUsesExtension = caps.drawIndirectCountViaExtension && !caps.drawIndirectCountCoreFeature;

    VkPhysicalDeviceMemoryProperties mem{};
    vkGetPhysicalDeviceMemoryProperties(phys, &mem);

    uint64_t deviceLocalBytes = 0;
    for (uint32_t i = 0; i < mem.memoryHeapCount; ++i) {
        if ((mem.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && mem.memoryHeaps[i].size > deviceLocalBytes)
            deviceLocalBytes = mem.memoryHeaps[i].size;
    }

    float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    qci.queueFamilyIndex = gfxFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;

    std::vector<const char*> extensions;
    extensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);

    if (useDynamicRendering && !caps.core13)
        extensions.push_back(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
    if (useSync2 && !caps.core13)
        extensions.push_back(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME);
    if (indirectCountUsesExtension)
        extensions.push_back(VK_KHR_DRAW_INDIRECT_COUNT_EXTENSION_NAME);
    if (shaderDrawParametersSupported && !caps.core11)
        extensions.push_back(VK_KHR_SHADER_DRAW_PARAMETERS_EXTENSION_NAME);

    // Device creation enables only feature bits queried as supported above.
    VkPhysicalDeviceShaderDrawParametersFeatures shaderDrawEnable{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DRAW_PARAMETERS_FEATURES };
    shaderDrawEnable.shaderDrawParameters = shaderDrawParametersSupported ? VK_TRUE : VK_FALSE;

    VkPhysicalDeviceDynamicRenderingFeaturesKHR dynamicEnable{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES_KHR };
    dynamicEnable.dynamicRendering = useDynamicRendering ? VK_TRUE : VK_FALSE;

    VkPhysicalDeviceSynchronization2FeaturesKHR sync2Enable{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES_KHR };
    sync2Enable.synchronization2 = useSync2 ? VK_TRUE : VK_FALSE;

    VkPhysicalDeviceVulkan12Features vulkan12Enable{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    // When using the promoted core path, this bit is mandatory: API version
    // 1.2+ alone does not guarantee drawIndirectCount is available.
    vulkan12Enable.drawIndirectCount = caps.drawIndirectCountCoreFeature ? VK_TRUE : VK_FALSE;

    void* enableChain = nullptr;
    if (caps.drawIndirectCountCoreFeature) {
        vulkan12Enable.pNext = enableChain;
        enableChain = &vulkan12Enable;
    }
    if (useSync2) {
        sync2Enable.pNext = enableChain;
        enableChain = &sync2Enable;
    }
    if (useDynamicRendering) {
        dynamicEnable.pNext = enableChain;
        enableChain = &dynamicEnable;
    }
    if (shaderDrawParametersSupported) {
        shaderDrawEnable.pNext = enableChain;
        enableChain = &shaderDrawEnable;
    }

    VkPhysicalDeviceFeatures2 enabled{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    enabled.features = {};
    enabled.features.multiDrawIndirect = multiDrawIndirectSupported ? VK_TRUE : VK_FALSE;
    enabled.features.drawIndirectFirstInstance = drawIndirectFirstInstanceSupported ? VK_TRUE : VK_FALSE;
    // Optional feature: enables storage-image formats beyond the Vulkan core set
    // (for example compact single/dual-channel AO targets) when the GPU supports it.
    enabled.features.shaderStorageImageExtendedFormats = storageImageExtendedFormatsSupported ? VK_TRUE : VK_FALSE;
    enabled.pNext = enableChain;

    VkDeviceCreateInfo dci{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    dci.pNext = &enabled;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    dci.ppEnabledExtensionNames = extensions.data();

    vkCheck(vkCreateDevice(phys, &dci, nullptr, &dev), "vkCreateDevice");
    vkGetDeviceQueue(dev, gfxFamily, 0, &gfxQ);
    if (!gfxQ)
        throw std::runtime_error("vkGetDeviceQueue returned a null graphics queue");

    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(phys, &props);
    CFGC_LOGF("GPU: %s", props.deviceName);
    CFGC_LOGF("Vulkan API: %u.%u.%u  vendor:0x%04x device:0x%04x", VK_VERSION_MAJOR(props.apiVersion), VK_VERSION_MINOR(props.apiVersion),
              VK_VERSION_PATCH(props.apiVersion), props.vendorID, props.deviceID);
    CFGC_LOGF("VRAM (device-local heap): %.0f MiB", deviceLocalBytes / 1048576.0);
    CFGC_LOGF("Shader draw parameters: %s", shaderDrawParametersSupported ? "enabled" : "disabled");
    CFGC_LOGF("Extended storage image formats: %s", storageImageExtendedFormatsSupported ? "enabled" : "disabled");
    CFGC_LOGF("Multi draw indirect: %s", multiDrawIndirectSupported ? "enabled" : "disabled");
    CFGC_LOGF("Draw indirect first instance: %s", drawIndirectFirstInstanceSupported ? "enabled" : "disabled");
    CFGC_LOGF("Dynamic rendering: %s", useDynamicRendering ? "enabled" : "disabled");
    CFGC_LOGF("Synchronization2: %s", useSync2 ? "enabled" : "disabled (legacy barrier fallback)");
    if (indirectCountSupported) {
        CFGC_LOGF("Draw indirect count: enabled (%s)",
                  indirectCountUsesExtension ? "VK_KHR_draw_indirect_count" : "Vulkan 1.2 drawIndirectCount feature");
    } else {
        CFGC_LOGF("Draw indirect count: disabled (device feature unavailable; chunk renderer uses direct draws)");
    }
    CFGC_LOGF("Indirect draw feature set available: %s (maxDrawIndirectCount=%u)", gpuDrivenIndirectSupported ? "yes" : "no",
              maxDrawIndirectCountLimit);
}

void VulkanContext::loadDeviceFunctionPointers()
{
    if (useDynamicRendering) {
        pfnCmdBeginRendering = reinterpret_cast<PFN_vkCmdBeginRenderingKHR>(vkGetDeviceProcAddr(dev, "vkCmdBeginRendering"));
        if (!pfnCmdBeginRendering) {
            pfnCmdBeginRendering = reinterpret_cast<PFN_vkCmdBeginRenderingKHR>(vkGetDeviceProcAddr(dev, "vkCmdBeginRenderingKHR"));
        }

        pfnCmdEndRendering = reinterpret_cast<PFN_vkCmdEndRenderingKHR>(vkGetDeviceProcAddr(dev, "vkCmdEndRendering"));
        if (!pfnCmdEndRendering) {
            pfnCmdEndRendering = reinterpret_cast<PFN_vkCmdEndRenderingKHR>(vkGetDeviceProcAddr(dev, "vkCmdEndRenderingKHR"));
        }

        if (!pfnCmdBeginRendering || !pfnCmdEndRendering)
            throw std::runtime_error("Dynamic rendering was enabled but its device commands are unavailable");
    }

    if (indirectCountSupported) {
        if (indirectCountUsesExtension) {
            // Do not call the unsuffixed core command when the core feature bit
            // was not enabled. The KHR entry point is the valid extension path.
            pfnCmdDrawIndexedIndirectCountKHR =
                reinterpret_cast<PFN_vkCmdDrawIndexedIndirectCountKHR>(vkGetDeviceProcAddr(dev, "vkCmdDrawIndexedIndirectCountKHR"));
            if (!pfnCmdDrawIndexedIndirectCountKHR)
                throw std::runtime_error("VK_KHR_draw_indirect_count was enabled but its KHR command pointer is unavailable");
        } else {
            pfnCmdDrawIndexedIndirectCount =
                reinterpret_cast<PFN_vkCmdDrawIndexedIndirectCount>(vkGetDeviceProcAddr(dev, "vkCmdDrawIndexedIndirectCount"));
            if (!pfnCmdDrawIndexedIndirectCount)
                throw std::runtime_error("Vulkan 1.2 drawIndirectCount was enabled but its core command pointer is unavailable");
        }
    }

    if (useSync2) {
        pfnCmdPipelineBarrier2 = reinterpret_cast<PFN_vkCmdPipelineBarrier2>(vkGetDeviceProcAddr(dev, "vkCmdPipelineBarrier2"));
        pfnCmdPipelineBarrier2KHR = reinterpret_cast<PFN_vkCmdPipelineBarrier2KHR>(vkGetDeviceProcAddr(dev, "vkCmdPipelineBarrier2KHR"));

        if (!pfnCmdPipelineBarrier2 && !pfnCmdPipelineBarrier2KHR)
            throw std::runtime_error("Synchronization2 was enabled but vkCmdPipelineBarrier2 is unavailable");
    }
}

void VulkanContext::createSwapchain()
{
    VkSurfaceCapabilitiesKHR caps{};
    vkCheck(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys, surf, &caps), "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");

    if ((caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0)
        throw std::runtime_error("Surface images do not support color-attachment usage");

    uint32_t formatCount = 0;
    vkCheck(vkGetPhysicalDeviceSurfaceFormatsKHR(phys, surf, &formatCount, nullptr), "vkGetPhysicalDeviceSurfaceFormatsKHR(count)");
    if (formatCount == 0)
        throw std::runtime_error("Surface exposes no swapchain formats");

    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    vkCheck(vkGetPhysicalDeviceSurfaceFormatsKHR(phys, surf, &formatCount, formats.data()), "vkGetPhysicalDeviceSurfaceFormatsKHR");

    VkSurfaceFormatKHR chosen = formats.front();
    auto preferFormat = [&](VkFormat format) {
        for (const auto& f : formats) {
            if (f.format == format && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                chosen = f;
                return true;
            }
        }
        return false;
    };

    if (!preferFormat(VK_FORMAT_B8G8R8A8_SRGB) && !preferFormat(VK_FORMAT_R8G8B8A8_SRGB) && !preferFormat(VK_FORMAT_B8G8R8A8_UNORM) &&
        !preferFormat(VK_FORMAT_R8G8B8A8_UNORM)) {
        chosen = formats.front();
    }

    uint32_t presentModeCount = 0;
    vkCheck(vkGetPhysicalDeviceSurfacePresentModesKHR(phys, surf, &presentModeCount, nullptr),
            "vkGetPhysicalDeviceSurfacePresentModesKHR(count)");
    if (presentModeCount == 0)
        throw std::runtime_error("Surface exposes no present modes");

    std::vector<VkPresentModeKHR> presentModes(presentModeCount);
    vkCheck(vkGetPhysicalDeviceSurfacePresentModesKHR(phys, surf, &presentModeCount, presentModes.data()),
            "vkGetPhysicalDeviceSurfacePresentModesKHR");

    // FIFO is guaranteed by Vulkan. Prefer MAILBOX when available.
    VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;
    if (std::find(presentModes.begin(), presentModes.end(), VK_PRESENT_MODE_MAILBOX_KHR) != presentModes.end()) {
        presentMode = VK_PRESENT_MODE_MAILBOX_KHR;
    }

    if (caps.currentExtent.width != UINT32_MAX) {
        swapExtent = caps.currentExtent;
    } else {
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(win, &width, &height);
        if (width <= 0 || height <= 0)
            throw std::runtime_error("Cannot create swapchain for a zero-sized framebuffer");

        swapExtent.width = std::clamp(static_cast<uint32_t>(width), caps.minImageExtent.width, caps.maxImageExtent.width);
        swapExtent.height = std::clamp(static_cast<uint32_t>(height), caps.minImageExtent.height, caps.maxImageExtent.height);
    }

    uint32_t imageCount = caps.minImageCount + 1;
    if (caps.maxImageCount != 0 && imageCount > caps.maxImageCount)
        imageCount = caps.maxImageCount;

    VkCompositeAlphaFlagBitsKHR compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    constexpr VkCompositeAlphaFlagBitsKHR alphaModes[] = { VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                                                           VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR };
    bool foundAlpha = false;
    for (const auto mode : alphaModes) {
        if (caps.supportedCompositeAlpha & mode) {
            compositeAlpha = mode;
            foundAlpha = true;
            break;
        }
    }
    if (!foundAlpha)
        throw std::runtime_error("Surface exposes no supported composite-alpha mode");

    VkSwapchainCreateInfoKHR sci{ VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
    sci.surface = surf;
    sci.minImageCount = imageCount;
    sci.imageFormat = chosen.format;
    sci.imageColorSpace = chosen.colorSpace;
    sci.imageExtent = swapExtent;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform = caps.currentTransform;
    sci.compositeAlpha = compositeAlpha;
    sci.presentMode = presentMode;
    sci.clipped = VK_TRUE;
    sci.oldSwapchain = VK_NULL_HANDLE;

    vkCheck(vkCreateSwapchainKHR(dev, &sci, nullptr, &swap), "vkCreateSwapchainKHR");
    swapFormat = chosen.format;

    uint32_t swapImageCount = 0;
    vkCheck(vkGetSwapchainImagesKHR(dev, swap, &swapImageCount, nullptr), "vkGetSwapchainImagesKHR(count)");
    if (swapImageCount == 0)
        throw std::runtime_error("Created swapchain contains no images");

    swapImages.resize(swapImageCount);
    vkCheck(vkGetSwapchainImagesKHR(dev, swap, &swapImageCount, swapImages.data()), "vkGetSwapchainImagesKHR");

    swapViews.assign(swapImageCount, VK_NULL_HANDLE);
    swapImageLayouts.assign(swapImageCount, VK_IMAGE_LAYOUT_UNDEFINED);
    renderFinished.assign(swapImageCount, VK_NULL_HANDLE);
    imagesInFlight.assign(swapImageCount, VK_NULL_HANDLE);

    VkSemaphoreCreateInfo semaphoreInfo{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };

    for (uint32_t i = 0; i < swapImageCount; ++i) {
        VkImageViewCreateInfo viewInfo{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        viewInfo.image = swapImages[i];
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = swapFormat;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.baseMipLevel = 0;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.baseArrayLayer = 0;
        viewInfo.subresourceRange.layerCount = 1;

        vkCheck(vkCreateImageView(dev, &viewInfo, nullptr, &swapViews[i]), "vkCreateImageView(swapchain)");

        vkCheck(vkCreateSemaphore(dev, &semaphoreInfo, nullptr, &renderFinished[i]), "vkCreateSemaphore(render-finished)");
    }
}

void VulkanContext::createDepthResources()
{
    const VkFormat candidates[] = { VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT };
    constexpr VkImageUsageFlags requiredDepthUsage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    constexpr VkFormatFeatureFlags requiredDepthFeatures =
        VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;

    depthFmt = VK_FORMAT_UNDEFINED;
    for (const VkFormat format : candidates) {
        // Format feature bits say the individual operations exist. The image
        // format query additionally verifies this exact combined usage tuple
        // and the current swapchain extent against implementation limits.
        if (!hasOptimalFormatFeatures(phys, format, requiredDepthFeatures))
            continue;
        if (!supportsOptimalImage2D(phys, format, requiredDepthUsage, swapExtent))
            continue;
        depthFmt = format;
        break;
    }

    if (depthFmt == VK_FORMAT_UNDEFINED) {
        throw std::runtime_error(
            "No depth format supports optimal-tiling depth attachment + sampled usage at the current swapchain extent");
    }

    CFGC_LOGF("Depth image format: %s (depth attachment + sampled usage validated at %ux%u)", formatName(depthFmt), swapExtent.width,
              swapExtent.height);

    // GTAO writes half-resolution AO images through storage descriptors and
    // samples the intermediate results in the blur/upsample passes. Validate
    // the combined usage (not just individual format feature bits) at the
    // full-resolution extent used by the final AO target.
    const bool r16Supported =
        hasOptimalFormatFeatures(phys, VK_FORMAT_R16_SFLOAT, VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) &&
        supportsOptimalImage2D(phys, VK_FORMAT_R16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, swapExtent);
    const bool r32Supported =
        hasOptimalFormatFeatures(phys, VK_FORMAT_R32_SFLOAT, VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) &&
        supportsOptimalImage2D(phys, VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, swapExtent);

    gtaoStorageFmt = VulkanImageFormatPolicy::chooseGtaoStorageFormat(storageImageExtendedFormatsSupported, r16Supported, r32Supported);
    if (gtaoStorageFmt == VK_FORMAT_UNDEFINED) {
        CFGC_LOGF("GTAO storage image format: unavailable (neither R16_SFLOAT nor R32_SFLOAT supports storage + sampling)");
    } else {
        const char* precision = gtaoStorageFmt == VK_FORMAT_R16_SFLOAT ? "16-bit preferred" : "32-bit core fallback";
        CFGC_LOGF("GTAO storage image format: %s (%s; storage + sampled usage validated at %ux%u)", formatName(gtaoStorageFmt), precision,
                  swapExtent.width, swapExtent.height);
    }

    const VkImageAspectFlags aspect = (depthFmt == VK_FORMAT_D32_SFLOAT_S8_UINT || depthFmt == VK_FORMAT_D24_UNORM_S8_UINT)
                                          ? (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)
                                          : VK_IMAGE_ASPECT_DEPTH_BIT;

    depthResources.assign(swapImages.size(), {});
    try {
        for (auto& depth : depthResources) {
            VkImageCreateInfo imageInfo{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
            imageInfo.imageType = VK_IMAGE_TYPE_2D;
            imageInfo.format = depthFmt;
            imageInfo.extent = { swapExtent.width, swapExtent.height, 1 };
            imageInfo.mipLevels = 1;
            imageInfo.arrayLayers = 1;
            imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
            imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
            imageInfo.usage = requiredDepthUsage;
            imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
            imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

            vkCheck(vkCreateImage(dev, &imageInfo, nullptr, &depth.image), "vkCreateImage(depth)");

            VkMemoryRequirements requirements{};
            vkGetImageMemoryRequirements(dev, depth.image, &requirements);

            VkMemoryAllocateInfo allocationInfo{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
            allocationInfo.allocationSize = requirements.size;
            allocationInfo.memoryTypeIndex = findMemoryType(phys, requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

            vkCheck(vkAllocateMemory(dev, &allocationInfo, nullptr, &depth.memory), "vkAllocateMemory(depth)");
            vkCheck(vkBindImageMemory(dev, depth.image, depth.memory, 0), "vkBindImageMemory(depth)");

            VkImageViewCreateInfo viewInfo{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
            viewInfo.image = depth.image;
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = depthFmt;
            viewInfo.subresourceRange.aspectMask = aspect;
            viewInfo.subresourceRange.baseMipLevel = 0;
            viewInfo.subresourceRange.levelCount = 1;
            viewInfo.subresourceRange.baseArrayLayer = 0;
            viewInfo.subresourceRange.layerCount = 1;

            vkCheck(vkCreateImageView(dev, &viewInfo, nullptr, &depth.view), "vkCreateImageView(depth-attachment)");

            // A combined depth/stencil attachment view is correct for rendering,
            // but sampled depth descriptors should expose only the depth aspect.
            if (aspect & VK_IMAGE_ASPECT_STENCIL_BIT) {
                VkImageViewCreateInfo sampledViewInfo = viewInfo;
                sampledViewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
                vkCheck(vkCreateImageView(dev, &sampledViewInfo, nullptr, &depth.sampledView), "vkCreateImageView(depth-sampled)");
            } else {
                depth.sampledView = depth.view;
            }
            depth.layout = VK_IMAGE_LAYOUT_UNDEFINED;
        }
    } catch (...) {
        for (auto& depth : depthResources) {
            if (depth.sampledView && depth.sampledView != depth.view)
                vkDestroyImageView(dev, depth.sampledView, nullptr);
            if (depth.view)
                vkDestroyImageView(dev, depth.view, nullptr);
            if (depth.image)
                vkDestroyImage(dev, depth.image, nullptr);
            if (depth.memory)
                vkFreeMemory(dev, depth.memory, nullptr);
            depth = {};
        }
        depthResources.clear();
        throw;
    }
}

void VulkanContext::createRenderPass()
{
    VkAttachmentDescription attachments[2]{};

    attachments[0].format = swapFormat;
    attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    attachments[1].format = depthFmt;
    attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference colorRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkAttachmentReference depthRef{ 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };

    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &colorRef;
    sub.pDepthStencilAttachment = &depthRef;

    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo rpci{ VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
    rpci.attachmentCount = 2;
    rpci.pAttachments = attachments;
    rpci.subpassCount = 1;
    rpci.pSubpasses = &sub;
    rpci.dependencyCount = 1;
    rpci.pDependencies = &dep;

    vkCheck(vkCreateRenderPass(dev, &rpci, nullptr, &rp), "vkCreateRenderPass");
}

void VulkanContext::createFramebuffers()
{
    framebuffers.assign(swapViews.size(), VK_NULL_HANDLE);
    for (size_t i = 0; i < swapViews.size(); ++i) {
        VkImageView attachments[] = { swapViews[i], depthResources[i].view };

        VkFramebufferCreateInfo framebufferInfo{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
        framebufferInfo.renderPass = rp;
        framebufferInfo.attachmentCount = 2;
        framebufferInfo.pAttachments = attachments;
        framebufferInfo.width = swapExtent.width;
        framebufferInfo.height = swapExtent.height;
        framebufferInfo.layers = 1;

        vkCheck(vkCreateFramebuffer(dev, &framebufferInfo, nullptr, &framebuffers[i]), "vkCreateFramebuffer");
    }
}

void VulkanContext::createCommands()
{
    VkCommandPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = gfxFamily;
    vkCheck(vkCreateCommandPool(dev, &pci, nullptr, &cmdPool), "vkCreateCommandPool");

    cmdBuffers.resize(MAX_FRAMES);
    VkCommandBufferAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = cmdPool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = (uint32_t)cmdBuffers.size();
    vkCheck(vkAllocateCommandBuffers(dev, &ai, cmdBuffers.data()), "vkAllocateCommandBuffers");
}

void VulkanContext::createSync()
{
    VkSemaphoreCreateInfo semaphoreInfo{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    VkFenceCreateInfo fenceInfo{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    for (uint32_t i = 0; i < MAX_FRAMES; ++i) {
        vkCheck(vkCreateSemaphore(dev, &semaphoreInfo, nullptr, &imageAvailable[i]), "vkCreateSemaphore(image-available)");
        vkCheck(vkCreateFence(dev, &fenceInfo, nullptr, &inFlight[i]), "vkCreateFence(in-flight)");
    }
}

void VulkanContext::cmdDrawIndexedIndirectCount(VkCommandBuffer cmd,
                                                VkBuffer indirectBuffer,
                                                VkDeviceSize indirectOffset,
                                                VkBuffer countBuffer,
                                                VkDeviceSize countOffset,
                                                uint32_t maxDrawCount,
                                                uint32_t stride) const
{
    if (indirectCountUsesExtension && pfnCmdDrawIndexedIndirectCountKHR) {
        pfnCmdDrawIndexedIndirectCountKHR(cmd, indirectBuffer, indirectOffset, countBuffer, countOffset, maxDrawCount, stride);
        return;
    }
    if (!indirectCountUsesExtension && pfnCmdDrawIndexedIndirectCount) {
        pfnCmdDrawIndexedIndirectCount(cmd, indirectBuffer, indirectOffset, countBuffer, countOffset, maxDrawCount, stride);
        return;
    }
    throw std::runtime_error("vkCmdDrawIndexedIndirectCount is unavailable; a fixed-count draw is not an equivalent fallback");
}

void VulkanContext::deferResourceDeletion(SmallFn<void()>&& fn)
{
    if (!fn)
        return;

    auto callback = std::make_shared<SmallFn<void()>>(std::move(fn));
    auto remaining = std::make_shared<std::atomic<uint32_t>>(MAX_FRAMES);
    for (uint32_t i = 0; i < MAX_FRAMES; ++i) {
        frameDeletion[i].push([callback, remaining]() mutable {
            if (remaining->fetch_sub(1, std::memory_order_acq_rel) == 1)
                (*callback)();
        });
    }
}

VkCommandBuffer VulkanContext::beginFrame()
{
    if (framebufferResized)
        return VK_NULL_HANDLE;

    const VkFence frameFence = inFlight[frameIndex];
    vkCheck(vkWaitForFences(dev, 1, &frameFence, VK_TRUE, UINT64_MAX), "vkWaitForFences(frame)");

    auto& images = transientImagesInFlight[frameIndex];
    transientImagesFree.insert(transientImagesFree.end(), images.begin(), images.end());
    images.clear();

    auto& buffers = transientBuffersInFlight[frameIndex];
    transientBuffersFree.insert(transientBuffersFree.end(), buffers.begin(), buffers.end());
    buffers.clear();

    frameDeletion[frameIndex].flush();

    // Do not reset the frame fence until a submission is guaranteed.
    const VkResult acquireResult = vkAcquireNextImageKHR(dev, swap, UINT64_MAX, imageAvailable[frameIndex], VK_NULL_HANDLE, &acquiredImage);

    if (acquireResult == VK_ERROR_OUT_OF_DATE_KHR) {
        framebufferResized = true;
        return VK_NULL_HANDLE;
    }
    if (acquireResult == VK_ERROR_SURFACE_LOST_KHR)
        throw std::runtime_error("Vulkan surface was lost; the surface must be recreated");
    if (acquireResult != VK_SUCCESS && acquireResult != VK_SUBOPTIMAL_KHR)
        vkFail("vkAcquireNextImageKHR", acquireResult);
    if (acquireResult == VK_SUBOPTIMAL_KHR)
        framebufferResized = true;

    if (acquiredImage >= imagesInFlight.size())
        throw std::runtime_error("Acquired swapchain image index is out of range");

    const VkFence imageFence = imagesInFlight[acquiredImage];
    if (imageFence != VK_NULL_HANDLE && imageFence != frameFence) {
        vkCheck(vkWaitForFences(dev, 1, &imageFence, VK_TRUE, UINT64_MAX), "vkWaitForFences(swapchain-image)");
    }

    VkCommandBuffer cmd = cmdBuffers[frameIndex];
    vkCheck(vkResetCommandBuffer(cmd, 0), "vkResetCommandBuffer");

    VkCommandBufferBeginInfo beginInfo{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkCheck(vkBeginCommandBuffer(cmd, &beginInfo), "vkBeginCommandBuffer");

    return cmd;
}

void VulkanContext::beginMainPass(VkCommandBuffer cmd)
{
    if (acquiredImage >= swapImages.size() || acquiredImage >= depthResources.size())
        throw std::runtime_error("beginMainPass called without a valid acquired swapchain image");

    if (useDynamicRendering) {
        VkImageMemoryBarrier colorBarrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        colorBarrier.oldLayout = swapImageLayouts[acquiredImage];
        colorBarrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        colorBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        colorBarrier.image = swapImages[acquiredImage];
        colorBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        colorBarrier.subresourceRange.levelCount = 1;
        colorBarrier.subresourceRange.layerCount = 1;
        colorBarrier.srcAccessMask = 0;
        colorBarrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        const VkPipelineStageFlags sourceStage =
            colorBarrier.oldLayout == VK_IMAGE_LAYOUT_UNDEFINED ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;

        vkCmdPipelineBarrier(cmd, sourceStage, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, nullptr, 0, nullptr, 1, &colorBarrier);
        swapImageLayouts[acquiredImage] = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        auto& depth = depthResources[acquiredImage];
        VkImageMemoryBarrier depthBarrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        depthBarrier.oldLayout = depth.layout;
        depthBarrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depthBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        depthBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        depthBarrier.image = depth.image;
        depthBarrier.subresourceRange.aspectMask = (depthFmt == VK_FORMAT_D32_SFLOAT_S8_UINT || depthFmt == VK_FORMAT_D24_UNORM_S8_UINT)
                                                       ? (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)
                                                       : VK_IMAGE_ASPECT_DEPTH_BIT;
        depthBarrier.subresourceRange.levelCount = 1;
        depthBarrier.subresourceRange.layerCount = 1;
        VkPipelineStageFlags sourceDepthStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        if (depth.layout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL) {
            sourceDepthStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            depthBarrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        } else if (depth.layout != VK_IMAGE_LAYOUT_UNDEFINED) {
            sourceDepthStage = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            depthBarrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        } else {
            depthBarrier.srcAccessMask = 0;
        }
        depthBarrier.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        vkCmdPipelineBarrier(cmd, sourceDepthStage, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &depthBarrier);
        depth.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        VkClearValue colorClear{};
        colorClear.color = { { 0.05f, 0.06f, 0.08f, 1.0f } };
        VkClearValue depthClear{};
        depthClear.depthStencil = { 1.0f, 0 };

        VkRenderingAttachmentInfoKHR colorAttachment{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR };
        colorAttachment.imageView = swapViews[acquiredImage];
        colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAttachment.clearValue = colorClear;

        VkRenderingAttachmentInfoKHR depthAttachment{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR };
        depthAttachment.imageView = depth.view;
        depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depthAttachment.clearValue = depthClear;

        VkRenderingInfoKHR renderingInfo{ VK_STRUCTURE_TYPE_RENDERING_INFO_KHR };
        renderingInfo.renderArea = { { 0, 0 }, swapExtent };
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachments = &colorAttachment;
        renderingInfo.pDepthAttachment = &depthAttachment;

        pfnCmdBeginRendering(cmd, &renderingInfo);
        return;
    }

    VkClearValue clears[2]{};
    clears[0].color = { { 0.05f, 0.06f, 0.08f, 1.0f } };
    clears[1].depthStencil = { 1.0f, 0 };

    VkRenderPassBeginInfo renderPassInfo{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
    renderPassInfo.renderPass = rp;
    renderPassInfo.framebuffer = framebuffers[acquiredImage];
    renderPassInfo.renderArea.extent = swapExtent;
    renderPassInfo.clearValueCount = 2;
    renderPassInfo.pClearValues = clears;
    vkCmdBeginRenderPass(cmd, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
}

void VulkanContext::endMainPass(VkCommandBuffer cmd)
{
    if (useDynamicRendering) {
        // RenderGraph owns image layout transitions, including PRESENT.
        // This helper only closes the rendering scope; do not insert a second
        // transition that would conflict with RenderGraph::end().
        if (!pfnCmdEndRendering)
            throw std::runtime_error("Dynamic rendering end command is unavailable");
        pfnCmdEndRendering(cmd);
        return;
    }

    vkCmdEndRenderPass(cmd);
}

void VulkanContext::endFrame()
{
    VkCommandBuffer cmd = cmdBuffers[frameIndex];
    vkCheck(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");

    const VkSemaphore waitSemaphore = imageAvailable[frameIndex];
    const VkSemaphore signalSemaphore = renderFinished[acquiredImage];
    const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;

    VkSubmitInfo submitInfo{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &waitSemaphore;
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &signalSemaphore;

    // Reset only immediately before the submit that will signal this fence.
    vkCheck(vkResetFences(dev, 1, &inFlight[frameIndex]), "vkResetFences(frame)");
    vkCheck(vkQueueSubmit(gfxQ, 1, &submitInfo, inFlight[frameIndex]), "vkQueueSubmit");
    imagesInFlight[acquiredImage] = inFlight[frameIndex];

    VkPresentInfoKHR presentInfo{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = &signalSemaphore;
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = &swap;
    presentInfo.pImageIndices = &acquiredImage;

    const VkResult presentResult = vkQueuePresentKHR(gfxQ, &presentInfo);
    if (presentResult == VK_ERROR_OUT_OF_DATE_KHR || presentResult == VK_SUBOPTIMAL_KHR) {
        framebufferResized = true;
    } else if (presentResult == VK_ERROR_SURFACE_LOST_KHR) {
        throw std::runtime_error("Vulkan surface was lost during presentation; recreate the surface");
    } else if (presentResult != VK_SUCCESS) {
        vkFail("vkQueuePresentKHR", presentResult);
    }

    frameIndex = (frameIndex + 1) % MAX_FRAMES;
}

void VulkanContext::cmdBeginLabel(VkCommandBuffer cmd, const char* name) const
{
    if (!pfnCmdBeginLabel || !name)
        return;
    VkDebugUtilsLabelEXT label{ VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT };
    label.pLabelName = name;
    pfnCmdBeginLabel(cmd, &label);
}

void VulkanContext::cmdEndLabel(VkCommandBuffer cmd) const
{
    if (!pfnCmdEndLabel)
        return;
    pfnCmdEndLabel(cmd);
}

void VulkanContext::setObjectName(VkObjectType type, uint64_t handle, const char* name) const
{
    if (!pfnSetObjectName || !name || handle == 0)
        return;
    VkDebugUtilsObjectNameInfoEXT ni{ VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT };
    ni.objectType = type;
    ni.objectHandle = handle;
    ni.pObjectName = name;
    pfnSetObjectName(dev, &ni);
}

void VulkanContext::cmdPipelineBarrier2(VkCommandBuffer cmd, const VkDependencyInfo& dep) const
{
    if (pfnCmdPipelineBarrier2) {
        pfnCmdPipelineBarrier2(cmd, &dep);
        return;
    }
    if (pfnCmdPipelineBarrier2KHR) {
        pfnCmdPipelineBarrier2KHR(cmd, &dep);
        return;
    }

    auto toLegacyStages = [](VkPipelineStageFlags2 stages) -> VkPipelineStageFlags {
        constexpr VkPipelineStageFlags2 legacyMask = 0xFFFFFFFFull;
        if ((stages & ~legacyMask) != 0)
            throw std::runtime_error("Synchronization2 stage mask cannot be represented by legacy Vulkan barriers");
        const auto result = static_cast<VkPipelineStageFlags>(stages & legacyMask);
        return result ? result : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    };
    auto toLegacyAccess = [](VkAccessFlags2 access) -> VkAccessFlags {
        constexpr VkAccessFlags2 legacyMask = 0xFFFFFFFFull;
        if ((access & ~legacyMask) != 0)
            throw std::runtime_error("Synchronization2 access mask cannot be represented by legacy Vulkan barriers");
        return static_cast<VkAccessFlags>(access & legacyMask);
    };

    VkPipelineStageFlags srcStages = 0;
    VkPipelineStageFlags dstStages = 0;

    std::vector<VkMemoryBarrier> memoryBarriers;
    memoryBarriers.reserve(dep.memoryBarrierCount);
    for (uint32_t i = 0; i < dep.memoryBarrierCount; ++i) {
        const auto& source = dep.pMemoryBarriers[i];
        VkMemoryBarrier barrier{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        barrier.srcAccessMask = toLegacyAccess(source.srcAccessMask);
        barrier.dstAccessMask = toLegacyAccess(source.dstAccessMask);
        memoryBarriers.push_back(barrier);
        srcStages |= toLegacyStages(source.srcStageMask);
        dstStages |= toLegacyStages(source.dstStageMask);
    }

    std::vector<VkBufferMemoryBarrier> bufferBarriers;
    bufferBarriers.reserve(dep.bufferMemoryBarrierCount);
    for (uint32_t i = 0; i < dep.bufferMemoryBarrierCount; ++i) {
        const auto& source = dep.pBufferMemoryBarriers[i];
        VkBufferMemoryBarrier barrier{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER };
        barrier.srcAccessMask = toLegacyAccess(source.srcAccessMask);
        barrier.dstAccessMask = toLegacyAccess(source.dstAccessMask);
        barrier.srcQueueFamilyIndex = source.srcQueueFamilyIndex;
        barrier.dstQueueFamilyIndex = source.dstQueueFamilyIndex;
        barrier.buffer = source.buffer;
        barrier.offset = source.offset;
        barrier.size = source.size;
        bufferBarriers.push_back(barrier);
        srcStages |= toLegacyStages(source.srcStageMask);
        dstStages |= toLegacyStages(source.dstStageMask);
    }

    std::vector<VkImageMemoryBarrier> imageBarriers;
    imageBarriers.reserve(dep.imageMemoryBarrierCount);
    for (uint32_t i = 0; i < dep.imageMemoryBarrierCount; ++i) {
        const auto& source = dep.pImageMemoryBarriers[i];
        VkImageMemoryBarrier barrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        barrier.srcAccessMask = toLegacyAccess(source.srcAccessMask);
        barrier.dstAccessMask = toLegacyAccess(source.dstAccessMask);
        barrier.oldLayout = source.oldLayout;
        barrier.newLayout = source.newLayout;
        barrier.srcQueueFamilyIndex = source.srcQueueFamilyIndex;
        barrier.dstQueueFamilyIndex = source.dstQueueFamilyIndex;
        barrier.image = source.image;
        barrier.subresourceRange = source.subresourceRange;
        imageBarriers.push_back(barrier);
        srcStages |= toLegacyStages(source.srcStageMask);
        dstStages |= toLegacyStages(source.dstStageMask);
    }

    if (srcStages == 0)
        srcStages = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    if (dstStages == 0)
        dstStages = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;

    vkCmdPipelineBarrier(cmd, srcStages, dstStages, dep.dependencyFlags, static_cast<uint32_t>(memoryBarriers.size()),
                         memoryBarriers.data(), static_cast<uint32_t>(bufferBarriers.size()), bufferBarriers.data(),
                         static_cast<uint32_t>(imageBarriers.size()), imageBarriers.data());
}

static bool transientImageKeyMatch(const VulkanContext::TransientImage2D& a,
                                   VkFormat format,
                                   VkExtent2D extent,
                                   VkImageUsageFlags usage,
                                   VkImageAspectFlags aspect)
{
    return a.format == format && a.extent.width == extent.width && a.extent.height == extent.height && a.usage == usage &&
           a.aspect == aspect;
}

VulkanContext::TransientImage2D VulkanContext::acquireTransientImage2D(std::string_view debugName,
                                                                       VkFormat format,
                                                                       VkExtent2D extent,
                                                                       VkImageUsageFlags usage,
                                                                       VkImageAspectFlags aspect)
{
    for (size_t i = 0; i < transientImagesFree.size(); ++i) {
        if (!transientImageKeyMatch(transientImagesFree[i], format, extent, usage, aspect))
            continue;
        auto r = transientImagesFree[i];
        transientImagesFree[i] = transientImagesFree.back();
        transientImagesFree.pop_back();
        if (!debugName.empty()) {
            setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)r.image, std::string(debugName).c_str());
            setObjectName(VK_OBJECT_TYPE_IMAGE_VIEW, (uint64_t)r.view, std::string(debugName).c_str());
        }
        return r;
    }

    VkFormatProperties formatProperties{};
    vkGetPhysicalDeviceFormatProperties(phys, format, &formatProperties);
    VkFormatFeatureFlags requiredFormatFeatures = 0;
    if (usage & VK_IMAGE_USAGE_SAMPLED_BIT)
        requiredFormatFeatures |= VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    if (usage & VK_IMAGE_USAGE_STORAGE_BIT)
        requiredFormatFeatures |= VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT;
    if (usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
        requiredFormatFeatures |= VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT;
    if (usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)
        requiredFormatFeatures |= VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT;
    if ((formatProperties.optimalTilingFeatures & requiredFormatFeatures) != requiredFormatFeatures) {
        throw std::runtime_error("Transient image format lacks the optimal-tiling feature bits required by its VkImageUsage flags");
    }

    // vkGetPhysicalDeviceFormatProperties alone does not prove that the exact
    // type/tiling/usage combination or requested dimensions are legal.
    if (!supportsOptimalImage2D(phys, format, usage, extent)) {
        throw std::runtime_error(
            "Transient image format/usage combination is unsupported or exceeds image limits (format=" + std::string(formatName(format)) +
            ", usage=" + std::to_string(usage) + ", extent=" + std::to_string(extent.width) + "x" + std::to_string(extent.height) + ")");
    }

    TransientImage2D r{};
    r.format = format;
    r.extent = extent;
    r.usage = usage;
    r.aspect = aspect;

    VkImageCreateInfo ici{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = format;
    ici.extent = VkExtent3D{ extent.width, extent.height, 1 };
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = usage;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    createImage2D(dev, phys, ici, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, r.image, r.memory, "acquireTransientImage2D");
    try {
        r.view = createImageView2D(dev, r.image, format, aspect, 1);
        if (usage & VK_IMAGE_USAGE_SAMPLED_BIT) {
            if ((aspect & VK_IMAGE_ASPECT_DEPTH_BIT) && (aspect & VK_IMAGE_ASPECT_STENCIL_BIT))
                r.sampledView = createImageView2D(dev, r.image, format, VK_IMAGE_ASPECT_DEPTH_BIT, 1);
            else
                r.sampledView = r.view;
        }
    } catch (...) {
        if (r.sampledView && r.sampledView != r.view)
            vkDestroyImageView(dev, r.sampledView, nullptr);
        if (r.view)
            vkDestroyImageView(dev, r.view, nullptr);
        if (r.image)
            vkDestroyImage(dev, r.image, nullptr);
        if (r.memory)
            vkFreeMemory(dev, r.memory, nullptr);
        throw;
    }
    if (!debugName.empty()) {
        setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)r.image, std::string(debugName).c_str());
        setObjectName(VK_OBJECT_TYPE_IMAGE_VIEW, (uint64_t)r.view, std::string(debugName).c_str());
    }
    return r;
}

void VulkanContext::retireTransientImage2D(TransientImage2D img)
{
    if (!img.image)
        return;
    transientImagesInFlight[frameIndex].push_back(img);
}

VulkanContext::TransientBuffer VulkanContext::acquireTransientBuffer(std::string_view debugName,
                                                                     VkDeviceSize size,
                                                                     VkBufferUsageFlags usage,
                                                                     VkMemoryPropertyFlags memFlags)
{
    for (size_t i = 0; i < transientBuffersFree.size(); ++i) {
        auto& f = transientBuffersFree[i];
        if (f.size == size && f.usage == usage && f.memFlags == memFlags) {
            auto r = f;
            transientBuffersFree[i] = transientBuffersFree.back();
            transientBuffersFree.pop_back();
            if (!debugName.empty())
                setObjectName(VK_OBJECT_TYPE_BUFFER, (uint64_t)r.buffer, std::string(debugName).c_str());
            return r;
        }
    }

    TransientBuffer r{};
    r.size = size;
    r.usage = usage;
    r.memFlags = memFlags;
    createBuffer(dev, phys, size, usage, memFlags, r.buffer, r.memory, "acquireTransientBuffer");
    if (!debugName.empty())
        setObjectName(VK_OBJECT_TYPE_BUFFER, (uint64_t)r.buffer, std::string(debugName).c_str());
    return r;
}

void VulkanContext::retireTransientBuffer(TransientBuffer buf)
{
    if (!buf.buffer)
        return;
    transientBuffersInFlight[frameIndex].push_back(buf);
}
