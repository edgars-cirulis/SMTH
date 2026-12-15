#pragma once
#include <GLFW/glfw3.h>
#include <vulkan/vulkan.h>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "engine/core/DeletionQueue.hpp"

class VulkanContext {
   public:
    void initWindow(int w, int h, const char* title);
    void initVulkan();
    void shutdown();
    bool shouldClose() const;
    void pollEvents() const;
    void deviceWaitIdle() const;
    GLFWwindow* window() const { return win; }
    VkInstance instance() const { return inst; }
    VkPhysicalDevice physicalDevice() const { return phys; }
    VkDevice device() const { return dev; }
    VkQueue graphicsQueue() const { return gfxQ; }
    uint32_t graphicsFamilyIndex() const { return gfxFamily; }
    VkSurfaceKHR surface() const { return surf; }
    VkSwapchainKHR swapchain() const { return swap; }
    VkFormat swapchainFormat() const { return swapFormat; }
    VkExtent2D swapchainExtent() const { return swapExtent; }
    const std::vector<VkImageView>& swapchainViews() const { return swapViews; }
    VkImage currentSwapchainImage() const;
    VkImageView currentSwapchainImageView() const;
    VkImageLayout currentSwapchainImageLayout() const;
    VkImageLayout* currentSwapchainImageLayoutPtr();
    VkImageView depthView() const;
    VkImageView depthSampleView() const;
    VkImageUsageFlags depthImageUsage() const { return VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT; }
    VkFormat depthFormat() const { return depthFmt; }
    VkFormat gtaoStorageFormat() const { return gtaoStorageFmt; }
    bool gtaoStorageFormatSupported() const { return gtaoStorageFmt != VK_FORMAT_UNDEFINED; }
    VkImageUsageFlags gtaoImageUsage() const { return VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT; }
    VkImage depthImage() const;
    VkImageLayout depthImageLayout() const;
    VkImageLayout* depthImageLayoutPtr();
    void beginRendering(VkCommandBuffer cmd, const VkRenderingInfoKHR& info) const;
    void endRendering(VkCommandBuffer cmd) const;
    VkRenderPass renderPass() const { return rp; }
    bool dynamicRenderingEnabled() const { return useDynamicRendering; }
    bool indirectCountEnabled() const { return indirectCountSupported; }
    bool gpuDrivenIndirectEnabled() const { return gpuDrivenIndirectSupported; }
    uint32_t maxDrawIndirectCount() const { return maxDrawIndirectCountLimit; }
    bool shaderDrawParametersEnabled() const { return shaderDrawParametersSupported; }
    bool storageImageExtendedFormatsEnabled() const { return storageImageExtendedFormatsSupported; }
    bool synchronization2Enabled() const { return useSync2; }
    void cmdBeginLabel(VkCommandBuffer cmd, const char* name) const;
    void cmdEndLabel(VkCommandBuffer cmd) const;
    void setObjectName(VkObjectType type, uint64_t handle, const char* name) const;
    void cmdPipelineBarrier2(VkCommandBuffer cmd, const VkDependencyInfo& dep) const;
    struct TransientImage2D {
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkExtent2D extent{};
        VkImageUsageFlags usage = 0;
        VkImageAspectFlags aspect = 0;
        VkImage image = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkImageView sampledView = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
    };
    struct TransientBuffer {
        VkDeviceSize size = 0;
        VkBufferUsageFlags usage = 0;
        VkMemoryPropertyFlags memFlags = 0;
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
    };
    TransientImage2D acquireTransientImage2D(std::string_view debugName,
                                             VkFormat format,
                                             VkExtent2D extent,
                                             VkImageUsageFlags usage,
                                             VkImageAspectFlags aspect);
    void retireTransientImage2D(TransientImage2D img);
    TransientBuffer acquireTransientBuffer(std::string_view debugName,
                                           VkDeviceSize size,
                                           VkBufferUsageFlags usage,
                                           VkMemoryPropertyFlags memFlags);
    void retireTransientBuffer(TransientBuffer buf);
    uint32_t currentFrameIndex() const { return frameIndex; }
    uint32_t imageIndex() const { return acquiredImage; }
    VkCommandBuffer beginFrame();
    void cmdDrawIndexedIndirectCount(VkCommandBuffer cmd,
                                     VkBuffer indirectBuffer,
                                     VkDeviceSize indirectOffset,
                                     VkBuffer countBuffer,
                                     VkDeviceSize countOffset,
                                     uint32_t maxDrawCount,
                                     uint32_t stride) const;
    void beginMainPass(VkCommandBuffer cmd);
    void endMainPass(VkCommandBuffer cmd);
    void endFrame();
    // Retire resources only after every frame slot that could reference them has
    // passed its fence. A single current-frame queue is insufficient when the
    // same mesh is referenced by multiple in-flight frames.
    void deferResourceDeletion(SmallFn<void()>&& fn);
    DeletionQueue& frameDeletionQueue() { return frameDeletion[frameIndex]; }
    DeletionQueue& deviceDeletionQueue() { return deviceDeletion; }
    void requestSwapchainRebuild();
    void recreateSwapchain();
    bool swapchainRebuildRequested() const { return framebufferResized; }
    uint64_t swapchainGeneration() const { return swapchainGen; }

   private:
    struct DepthResource {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkImageView sampledView = VK_NULL_HANDLE;
        VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    };
    void createInstance();
    void createSurface();
    void pickPhysicalDevice();
    void createDevice();
    void createSwapchain();
    void createDepthResources();
    void createRenderPass();
    void createFramebuffers();
    void createCommands();
    void createSync();
    void cleanupSwapchain();
    void createOrResizeSwapchain();
    void loadDeviceFunctionPointers();
    GLFWwindow* win = nullptr;
    VkInstance inst = VK_NULL_HANDLE;
    VkSurfaceKHR surf = VK_NULL_HANDLE;
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkDevice dev = VK_NULL_HANDLE;
    uint32_t gfxFamily = 0;
    VkQueue gfxQ = VK_NULL_HANDLE;
    VkSwapchainKHR swap = VK_NULL_HANDLE;
    VkFormat swapFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D swapExtent{};
    std::vector<VkImage> swapImages;
    std::vector<VkImageView> swapViews;
    std::vector<VkImageLayout> swapImageLayouts;
    VkFormat depthFmt = VK_FORMAT_UNDEFINED;
    VkFormat gtaoStorageFmt = VK_FORMAT_UNDEFINED;
    std::vector<DepthResource> depthResources;
    VkRenderPass rp = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> framebuffers;
    bool useDynamicRendering = false;
    bool useSync2 = false;
    bool indirectCountSupported = false;
    bool multiDrawIndirectSupported = false;
    bool drawIndirectFirstInstanceSupported = false;
    bool gpuDrivenIndirectSupported = false;
    uint32_t maxDrawIndirectCountLimit = 1;
    bool indirectCountUsesExtension = false;
    bool shaderDrawParametersSupported = false;
    bool storageImageExtendedFormatsSupported = false;
    PFN_vkCmdBeginRenderingKHR pfnCmdBeginRendering = nullptr;
    PFN_vkCmdEndRenderingKHR pfnCmdEndRendering = nullptr;
    PFN_vkCmdDrawIndexedIndirectCount pfnCmdDrawIndexedIndirectCount = nullptr;
    PFN_vkCmdDrawIndexedIndirectCountKHR pfnCmdDrawIndexedIndirectCountKHR = nullptr;
    PFN_vkCmdPipelineBarrier2 pfnCmdPipelineBarrier2 = nullptr;
    PFN_vkCmdPipelineBarrier2KHR pfnCmdPipelineBarrier2KHR = nullptr;
    VkDebugUtilsMessengerEXT debugMessenger = VK_NULL_HANDLE;
    PFN_vkGetPhysicalDeviceFeatures2 pfnGetPhysicalDeviceFeatures2 = nullptr;
    PFN_vkCreateDebugUtilsMessengerEXT pfnCreateDebugUtilsMessenger = nullptr;
    PFN_vkDestroyDebugUtilsMessengerEXT pfnDestroyDebugUtilsMessenger = nullptr;
    PFN_vkCmdBeginDebugUtilsLabelEXT pfnCmdBeginLabel = nullptr;
    PFN_vkCmdEndDebugUtilsLabelEXT pfnCmdEndLabel = nullptr;
    PFN_vkSetDebugUtilsObjectNameEXT pfnSetObjectName = nullptr;
    bool validationEnabled = false;
    uint32_t instanceApiVersion = VK_API_VERSION_1_0;
    VkCommandPool cmdPool = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> cmdBuffers;
    static constexpr uint32_t MAX_FRAMES = 2;
    uint32_t frameIndex = 0;
    uint32_t acquiredImage = 0;
    VkSemaphore imageAvailable[MAX_FRAMES]{};
    std::vector<VkSemaphore> renderFinished;
    VkFence inFlight[MAX_FRAMES]{};
    std::vector<VkFence> imagesInFlight;
    DeletionQueue frameDeletion[MAX_FRAMES]{};
    DeletionQueue deviceDeletion{};
    std::vector<TransientImage2D> transientImagesFree;
    std::vector<TransientBuffer> transientBuffersFree;
    std::vector<TransientImage2D> transientImagesInFlight[MAX_FRAMES];
    std::vector<TransientBuffer> transientBuffersInFlight[MAX_FRAMES];
    bool framebufferResized = false;
    uint64_t swapchainGen = 0;
};
