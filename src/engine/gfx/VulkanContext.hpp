#pragma once

#include "Resources.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Engine::Platform {
class Window;
}

namespace Engine::Gfx {

inline constexpr std::uint32_t kFramesInFlight = 2;
// Sampled depth support is mandatory for D32; the device check covers the
// attachment half.
inline constexpr VkFormat kDepthFormat = VK_FORMAT_D32_SFLOAT;

// The frame being recorded.
struct Frame {
    VkCommandBuffer cmd{};
    std::uint32_t slot = 0;  // Index for per-frame-in-flight resources.
    VkImage colorImage{};
    VkImageView colorView{};
};

// Instance, device, swapchain and frame pacing. Needs Vulkan 1.2 with dynamic
// rendering and synchronization2, either core (1.3) or as KHR extensions.
class VulkanContext {
   public:
    explicit VulkanContext(Platform::Window& window);
    ~VulkanContext();

    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    DeviceRef deviceRef() const noexcept { return { device(), physical }; }
    VkDevice device() const noexcept { return logical.handle; }
    VkQueue queue() const noexcept { return graphicsQueue; }
    std::uint32_t queueFamily() const noexcept { return graphicsFamily; }
    const std::string& deviceName() const noexcept { return physicalName; }

    VkFormat colorFormat() const noexcept { return swapchainFormat; }
    // False for UNORM swapchains, where shaders have to encode sRGB themselves.
    bool colorFormatIsSrgb() const noexcept;
    VkExtent2D extent() const noexcept { return swapchainExtent; }
    // Shared by all frames, so writes to it need a barrier against the last one.
    // Has sampleCount() samples.
    const Image& depthBuffer() const noexcept { return depth; }
    // Multisampling of the main pass: 4x where the device allows it, else 1.
    VkSampleCountFlagBits sampleCount() const noexcept { return samples; }
    // The multisampled colour target that is resolved into the swapchain image.
    // Empty (no view) when sampleCount() is 1. Shared by all frames.
    const Image& multisampledColor() const noexcept { return msaaColor; }

    void waitIdle() const;
    // Rebuilds the swapchain if the window was resized or it went out of date.
    void updateSwapchain();
    // Waits for a frame slot, acquires an image and starts recording. Empty if
    // there is nothing to draw to.
    std::optional<Frame> beginFrame();
    // Submits and presents the frame returned by beginFrame().
    void endFrame();
    // Destroys the buffer once no submitted or recording frame can be using it.
    void retire(Buffer&& buffer);

    void beginRendering(VkCommandBuffer cmd, const VkRenderingInfo& info) const { cmdBeginRendering(cmd, &info); }
    void endRendering(VkCommandBuffer cmd) const { cmdEndRendering(cmd); }
    void barrier(VkCommandBuffer cmd, std::span<const VkImageMemoryBarrier2> images, std::span<const VkMemoryBarrier2> memory = {}) const;
    void beginLabel(VkCommandBuffer cmd, const char* name) const;
    void endLabel(VkCommandBuffer cmd) const;

   private:
    struct InstanceObjects {
        ~InstanceObjects();
        VkInstance handle{};
        VkDebugUtilsMessengerEXT messenger{};
        VkSurfaceKHR surface{};
    };
    struct LogicalDevice {
        ~LogicalDevice();
        VkDevice handle{};
    };
    struct FrameSlot {
        VkCommandBuffer cmd{};
        UniqueSemaphore imageAvailable;
        UniqueFence inFlight;
        std::vector<Buffer> retired;
    };

    void createInstance();
    void pickPhysicalDevice();
    void createDevice();
    void createFrameSlots();
    void createSwapchain();

    // Destroyed bottom to top.
    Platform::Window& window;
    InstanceObjects instance;
    VkPhysicalDevice physical{};
    std::string physicalName;
    std::uint32_t deviceApiVersion = 0;
    std::uint32_t graphicsFamily = 0;
    LogicalDevice logical;
    VkQueue graphicsQueue{};

    PFN_vkCmdBeginRendering cmdBeginRendering = nullptr;
    PFN_vkCmdEndRendering cmdEndRendering = nullptr;
    PFN_vkCmdPipelineBarrier2 cmdPipelineBarrier2 = nullptr;
    PFN_vkCmdBeginDebugUtilsLabelEXT cmdBeginLabel = nullptr;
    PFN_vkCmdEndDebugUtilsLabelEXT cmdEndLabel = nullptr;

    UniqueCommandPool commandPool;
    std::array<FrameSlot, kFramesInFlight> slots;

    UniqueSwapchain swapchain;
    VkFormat swapchainFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D swapchainExtent{};
    std::vector<VkImage> images;
    std::vector<UniqueImageView> imageViews;
    std::vector<UniqueSemaphore> renderFinished;  // One per swapchain image.
    Image depth;
    Image msaaColor;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;

    std::uint32_t currentSlot = 0;
    std::uint32_t imageIndex = 0;
    bool recording = false;
    bool swapchainOutdated = false;
};

}  // namespace Engine::Gfx
