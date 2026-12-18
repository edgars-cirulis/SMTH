#pragma once

#include "Resources.hpp"
#include "engine/core/Settings.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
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
    VulkanContext(Platform::Window& window, const GraphicsSettings& settings);
    ~VulkanContext();

    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    DeviceRef deviceRef() const noexcept { return { device(), physical }; }
    VkDevice device() const noexcept { return logical.handle; }
    VkQueue queue() const noexcept { return graphicsQueue; }
    std::uint32_t queueFamily() const noexcept { return graphicsFamily; }
    VkPhysicalDevice physicalDevice() const noexcept { return physical; }
    const std::string& deviceName() const noexcept { return physicalName; }
    const VkPhysicalDeviceLimits& limits() const noexcept { return deviceLimits; }

    // Draw calls that take their parameters from a buffer, many at a time, and
    // may use a first instance other than zero. Otherwise draw one by one.
    bool multiDrawIndirect() const noexcept { return multiDrawSupported; }
    // The anisotropy the sampler may use, at least 1.
    float maxAnisotropy() const noexcept { return anisotropyLimit; }
    // Shared by every graphics pipeline; saved to pipeline_cache.bin on exit so
    // the next start does not recompile the shaders.
    VkPipelineCache pipelineCache() const noexcept { return cacheHandle.get(); }
    // Whether timestamps can be written on the graphics queue, and what one tick is.
    bool timestampsSupported() const noexcept { return timestampBits > 0; }
    std::uint64_t timestampMask() const noexcept { return timestampBits >= 64 ? ~0ull : (1ull << timestampBits) - 1; }
    double timestampNanoseconds() const noexcept { return static_cast<double>(deviceLimits.timestampPeriod); }

    VkFormat colorFormat() const noexcept { return swapchainFormat; }
    // False for UNORM swapchains, where shaders have to encode sRGB themselves.
    bool colorFormatIsSrgb() const noexcept;
    VkExtent2D extent() const noexcept { return swapchainExtent; }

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
    // For things that are recycled instead of destroyed: anything noted down with
    // frameSerial() can be reused once completedSerial() has reached that number.
    std::uint64_t frameSerial() const noexcept { return submittedFrames + 1; }
    std::uint64_t completedSerial() const noexcept { return finishedFrames; }

    void beginRendering(VkCommandBuffer cmd, const VkRenderingInfo& info) const { cmdBeginRendering(cmd, &info); }
    void endRendering(VkCommandBuffer cmd) const { cmdEndRendering(cmd); }
    void barrier(VkCommandBuffer cmd, std::span<const VkImageMemoryBarrier2> images, std::span<const VkMemoryBarrier2> memory = {}) const;
    void beginLabel(VkCommandBuffer cmd, const char* name) const;
    void endLabel(VkCommandBuffer cmd) const;
    // Names an object for RenderDoc, Nsight and the validation layers. Does nothing
    // where VK_EXT_debug_utils is missing.
    void setName(VkObjectType type, std::uint64_t handle, const char* name) const;
    template <typename Handle>
    void name(Handle handle, const char* text) const
    {
        setName(objectTypeOf<Handle>(), reinterpret_cast<std::uint64_t>(handle), text);
    }
    void writeTimestamp(VkCommandBuffer cmd, VkQueryPool pool, std::uint32_t index) const;

   private:
    template <typename Handle>
    static constexpr VkObjectType objectTypeOf()
    {
        if constexpr (std::is_same_v<Handle, VkBuffer>)
            return VK_OBJECT_TYPE_BUFFER;
        else if constexpr (std::is_same_v<Handle, VkImage>)
            return VK_OBJECT_TYPE_IMAGE;
        else if constexpr (std::is_same_v<Handle, VkImageView>)
            return VK_OBJECT_TYPE_IMAGE_VIEW;
        else if constexpr (std::is_same_v<Handle, VkPipeline>)
            return VK_OBJECT_TYPE_PIPELINE;
        else if constexpr (std::is_same_v<Handle, VkSampler>)
            return VK_OBJECT_TYPE_SAMPLER;
        else if constexpr (std::is_same_v<Handle, VkDescriptorSet>)
            return VK_OBJECT_TYPE_DESCRIPTOR_SET;
        else if constexpr (std::is_same_v<Handle, VkCommandBuffer>)
            return VK_OBJECT_TYPE_COMMAND_BUFFER;
        else if constexpr (std::is_same_v<Handle, VkQueryPool>)
            return VK_OBJECT_TYPE_QUERY_POOL;
        else
            static_assert(sizeof(Handle) == 0, "Add the object type of this handle");
    }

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
        std::uint64_t serial = 0;  // The number of the frame that last used this slot.
    };

    void createInstance();
    void pickPhysicalDevice();
    void createDevice();
    void createPipelineCache();
    void savePipelineCache() const noexcept;
    void createFrameSlots();
    void createSwapchain();

    // Destroyed bottom to top.
    Platform::Window& window;
    InstanceObjects instance;
    GraphicsSettings settings;
    VkPhysicalDevice physical{};
    VkPhysicalDeviceLimits deviceLimits{};
    VkPhysicalDeviceProperties deviceProperties{};
    std::string physicalName;
    std::uint32_t deviceApiVersion = 0;
    std::uint32_t graphicsFamily = 0;
    LogicalDevice logical;
    VkQueue graphicsQueue{};

    PFN_vkCmdBeginRendering cmdBeginRendering = nullptr;
    PFN_vkCmdEndRendering cmdEndRendering = nullptr;
    PFN_vkCmdPipelineBarrier2 cmdPipelineBarrier2 = nullptr;
    PFN_vkCmdWriteTimestamp2 cmdWriteTimestamp2 = nullptr;
    PFN_vkCmdBeginDebugUtilsLabelEXT cmdBeginLabel = nullptr;
    PFN_vkCmdEndDebugUtilsLabelEXT cmdEndLabel = nullptr;
    PFN_vkSetDebugUtilsObjectNameEXT setObjectName = nullptr;

    bool multiDrawSupported = false;
    float anisotropyLimit = 1.0f;
    std::uint32_t timestampBits = 0;
    UniquePipelineCache cacheHandle;  // Destroyed before the device.

    UniqueCommandPool commandPool;
    std::array<FrameSlot, kFramesInFlight> slots;

    UniqueSwapchain swapchain;
    VkFormat swapchainFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D swapchainExtent{};
    std::vector<VkImage> images;
    std::vector<UniqueImageView> imageViews;
    std::vector<UniqueSemaphore> renderFinished;  // One per swapchain image.

    std::uint64_t submittedFrames = 0;
    std::uint64_t finishedFrames = 0;
    std::uint32_t currentSlot = 0;
    std::uint32_t imageIndex = 0;
    bool recording = false;
    bool swapchainOutdated = false;
};

}  // namespace Engine::Gfx
