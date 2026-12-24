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
inline constexpr VkFormat kDepthFormat = VK_FORMAT_D32_SFLOAT;

struct Frame {
    VkCommandBuffer cmd{};
    std::uint32_t slot = 0;
    VkImage colorImage{};
    VkImageView colorView{};
};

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

    bool anisotropy() const noexcept { return anisotropySupported; }
    bool multiDrawIndirect() const noexcept { return multiDrawSupported; }
    VkPipelineCache pipelineCache() const noexcept { return cacheHandle.get(); }
    bool timestampsSupported() const noexcept { return timestampBits > 0; }
    std::uint64_t timestampMask() const noexcept { return timestampBits >= 64 ? ~0ull : (1ull << timestampBits) - 1; }
    double timestampNanoseconds() const noexcept { return static_cast<double>(deviceLimits.timestampPeriod); }

    VkFormat colorFormat() const noexcept { return swapchainFormat; }
    bool colorFormatIsSrgb() const noexcept;
    VkExtent2D extent() const noexcept { return swapchainExtent; }

    void waitIdle() const;
    void updateSwapchain();
    void setPresentMode(PresentMode mode) noexcept
    {
        swapchainOutdated |= settings.presentMode != mode;
        settings.presentMode = mode;
    }
    std::optional<Frame> beginFrame();
    void endFrame();
    void retire(Buffer&& buffer);
    std::uint64_t frameSerial() const noexcept { return submittedFrames + 1; }
    std::uint64_t completedSerial() const noexcept { return finishedFrames; }

    void beginRendering(VkCommandBuffer cmd, const VkRenderingInfo& info) const { cmdBeginRendering(cmd, &info); }
    void endRendering(VkCommandBuffer cmd) const { cmdEndRendering(cmd); }
    void barrier(VkCommandBuffer cmd, std::span<const VkImageMemoryBarrier2> images, std::span<const VkMemoryBarrier2> memory = {}) const;
    void beginLabel(VkCommandBuffer cmd, const char* name) const;
    void endLabel(VkCommandBuffer cmd) const;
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
        std::uint64_t serial = 0;
    };

    void createInstance();
    void pickPhysicalDevice();
    void createDevice();
    void createPipelineCache();
    void savePipelineCache() const noexcept;
    void createFrameSlots();
    void createSwapchain();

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
    bool anisotropySupported = false;
    std::uint32_t timestampBits = 0;
    UniquePipelineCache cacheHandle;

    UniqueCommandPool commandPool;
    std::array<FrameSlot, kFramesInFlight> slots;

    UniqueSwapchain swapchain;
    VkFormat swapchainFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D swapchainExtent{};
    std::vector<VkImage> images;
    std::vector<UniqueImageView> imageViews;
    std::vector<UniqueSemaphore> renderFinished;

    std::uint64_t submittedFrames = 0;
    std::uint64_t finishedFrames = 0;
    std::uint32_t currentSlot = 0;
    std::uint32_t imageIndex = 0;
    bool recording = false;
    bool swapchainOutdated = false;
};
}
