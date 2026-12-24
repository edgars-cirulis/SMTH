#pragma once

#include "Resources.hpp"
#include "VulkanContext.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace Engine::Gfx {
class Uploader {
   public:
    explicit Uploader(const VulkanContext& context, VkDeviceSize batchCapacity = 16ull * 1024 * 1024);
    ~Uploader();

    Uploader(const Uploader&) = delete;
    Uploader& operator=(const Uploader&) = delete;

    void toBuffer(VkBuffer destination, VkDeviceSize offset, std::span<const std::byte> data);
    void toVolume(VkImage image, std::uint32_t width, std::uint32_t height, std::uint32_t depth, std::span<const std::byte> pixels);
    void toImage(VkImage image, std::uint32_t mip, VkExtent2D size, std::span<const std::byte> pixels);
    VkCommandBuffer commands() { return stage(0).cmd; }
    void submit();

   private:
    struct Batch {
        VkCommandBuffer cmd{};
        UniqueFence fence;
        Buffer staging;
    };
    struct Staged {
        VkCommandBuffer cmd;
        VkBuffer buffer;
        VkDeviceSize offset;
        std::byte* data;
    };

    Staged stage(VkDeviceSize size);

    const VulkanContext& context;
    UniqueCommandPool commandPool;
    std::array<Batch, kFramesInFlight> batches;
    std::size_t current = 0;
    VkDeviceSize used = 0;
    bool recording = false;
};
}
