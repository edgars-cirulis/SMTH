#pragma once

#include "Resources.hpp"
#include "TextureMipChain.hpp"
#include "VulkanContext.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace Engine::Gfx {

// Copies data into device-local buffers and images through a staging buffer.
// Copies are batched and submitted on the graphics queue ahead of the frame
// that reads them.
class Uploader {
   public:
    explicit Uploader(const VulkanContext& context, VkDeviceSize batchCapacity = 16ull * 1024 * 1024);
    ~Uploader();

    Uploader(const Uploader&) = delete;
    Uploader& operator=(const Uploader&) = delete;

    // For vertex and index buffers.
    void toBuffer(VkBuffer destination, VkDeviceSize offset, std::span<const std::byte> data);
    // Fills every level of a new image and leaves it ready for sampling.
    void toImage(VkImage image, std::span<const TextureMipLevel> levels);
    // Submits the recorded copies. Does nothing if there are none.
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

    // Reserves staging space, submitting the current batch first if it is full.
    Staged stage(VkDeviceSize size);

    const VulkanContext& context;
    UniqueCommandPool commandPool;
    std::array<Batch, kFramesInFlight> batches;
    std::size_t current = 0;
    VkDeviceSize used = 0;
    bool recording = false;
};

}  // namespace Engine::Gfx
