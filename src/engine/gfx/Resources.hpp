#pragma once

#include <vulkan/vulkan.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace Engine::Gfx {
template <typename Handle, auto Destroy>
class Unique {
   public:
    Unique() = default;
    Unique(VkDevice device, Handle handle) noexcept : device(device), handle(handle) {}
    Unique(Unique&& other) noexcept : device(other.device), handle(std::exchange(other.handle, Handle{})) {}
    Unique& operator=(Unique&& other) noexcept
    {
        if (this != &other) {
            reset();
            device = other.device;
            handle = std::exchange(other.handle, Handle{});
        }
        return *this;
    }
    ~Unique() { reset(); }

    Handle get() const noexcept { return handle; }
    void reset() noexcept
    {
        if (handle)
            Destroy(device, std::exchange(handle, Handle{}), nullptr);
    }

   private:
    VkDevice device{};
    Handle handle{};
};

using UniqueBuffer = Unique<VkBuffer, vkDestroyBuffer>;
using UniqueCommandPool = Unique<VkCommandPool, vkDestroyCommandPool>;
using UniqueDescriptorPool = Unique<VkDescriptorPool, vkDestroyDescriptorPool>;
using UniqueDescriptorSetLayout = Unique<VkDescriptorSetLayout, vkDestroyDescriptorSetLayout>;
using UniqueFence = Unique<VkFence, vkDestroyFence>;
using UniqueImage = Unique<VkImage, vkDestroyImage>;
using UniqueImageView = Unique<VkImageView, vkDestroyImageView>;
using UniqueMemory = Unique<VkDeviceMemory, vkFreeMemory>;
using UniquePipeline = Unique<VkPipeline, vkDestroyPipeline>;
using UniquePipelineCache = Unique<VkPipelineCache, vkDestroyPipelineCache>;
using UniquePipelineLayout = Unique<VkPipelineLayout, vkDestroyPipelineLayout>;
using UniqueQueryPool = Unique<VkQueryPool, vkDestroyQueryPool>;
using UniqueSampler = Unique<VkSampler, vkDestroySampler>;
using UniqueSemaphore = Unique<VkSemaphore, vkDestroySemaphore>;
using UniqueShaderModule = Unique<VkShaderModule, vkDestroyShaderModule>;
using UniqueSwapchain = Unique<VkSwapchainKHR, vkDestroySwapchainKHR>;

struct DeviceRef {
    VkDevice device{};
    VkPhysicalDevice physicalDevice{};
};

class Buffer {
   public:
    Buffer() = default;
    Buffer(DeviceRef device, VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties);
    Buffer(Buffer&&) noexcept = default;
    Buffer& operator=(Buffer&& other) noexcept
    {
        const Buffer old(std::move(*this));
        memory = std::move(other.memory);
        buffer = std::move(other.buffer);
        byteSize = other.byteSize;
        mappedData = other.mappedData;
        return *this;
    }

    VkBuffer handle() const noexcept { return buffer.get(); }
    VkDeviceSize size() const noexcept { return byteSize; }
    std::byte* mapped() const noexcept { return mappedData; }
    void write(const void* data, std::size_t bytes) const;

   private:
    UniqueMemory memory;
    UniqueBuffer buffer;
    VkDeviceSize byteSize = 0;
    std::byte* mappedData = nullptr;
};

class Image {
   public:
    Image() = default;
    Image(DeviceRef device, const VkImageCreateInfo& info, VkImageAspectFlags aspect);
    Image(Image&&) noexcept = default;
    Image& operator=(Image&& other) noexcept
    {
        const Image old(std::move(*this));
        memory = std::move(other.memory);
        image = std::move(other.image);
        imageView = std::move(other.imageView);
        return *this;
    }

    VkImage handle() const noexcept { return image.get(); }
    VkImageView view() const noexcept { return imageView.get(); }

   private:
    UniqueMemory memory;
    UniqueImage image;
    UniqueImageView imageView;
};

UniqueImageView createImageView(VkDevice device,
                                VkImage image,
                                VkImageViewType type,
                                VkFormat format,
                                const VkImageSubresourceRange& range);
UniqueDescriptorSetLayout createDescriptorSetLayout(VkDevice device, std::span<const VkDescriptorSetLayoutBinding> bindings);
UniqueDescriptorPool createDescriptorPool(VkDevice device, std::uint32_t maxSets, std::span<const VkDescriptorPoolSize> sizes);
VkDescriptorSet allocateDescriptorSet(VkDevice device, VkDescriptorPool pool, VkDescriptorSetLayout layout);
}
