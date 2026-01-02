#include "Resources.hpp"

#include "VulkanCheck.hpp"

#include <cstring>

namespace Engine::Gfx {
namespace {
UniqueMemory allocate(DeviceRef ref, const VkMemoryRequirements& requirements, VkMemoryPropertyFlags properties)
{
    VkPhysicalDeviceMemoryProperties available{};
    vkGetPhysicalDeviceMemoryProperties(ref.physicalDevice, &available);

    for (std::uint32_t type = 0; type < available.memoryTypeCount; ++type) {
        if ((requirements.memoryTypeBits & (1u << type)) == 0 || (available.memoryTypes[type].propertyFlags & properties) != properties)
            continue;
        const VkMemoryAllocateInfo info{ .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
                                         .allocationSize = requirements.size,
                                         .memoryTypeIndex = type };
        VkDeviceMemory memory{};
        vkCheck(vkAllocateMemory(ref.device, &info, nullptr, &memory), "vkAllocateMemory");
        return { ref.device, memory };
    }
    throw std::runtime_error("No compatible Vulkan memory type");
}
}

Buffer::Buffer(DeviceRef ref, VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties) : byteSize(size)
{
    const VkBufferCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = usage, .sharingMode = VK_SHARING_MODE_EXCLUSIVE
    };
    VkBuffer handle{};
    vkCheck(vkCreateBuffer(ref.device, &info, nullptr, &handle), "vkCreateBuffer");
    buffer = { ref.device, handle };

    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(ref.device, handle, &requirements);
    memory = allocate(ref, requirements, properties);
    vkCheck(vkBindBufferMemory(ref.device, handle, memory.get(), 0), "vkBindBufferMemory");

    if (properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
        void* data = nullptr;
        vkCheck(vkMapMemory(ref.device, memory.get(), 0, size, 0, &data), "vkMapMemory");
        mappedData = static_cast<std::byte*>(data);
    }
}

void Buffer::write(const void* data, std::size_t bytes) const
{
    if (!mappedData || bytes > byteSize)
        throw std::logic_error("Buffer::write needs a mapped buffer that is large enough");
    std::memcpy(mappedData, data, bytes);
}

Image::Image(DeviceRef ref, const VkImageCreateInfo& info, VkImageAspectFlags aspect)
{
    VkImage handle{};
    vkCheck(vkCreateImage(ref.device, &info, nullptr, &handle), "vkCreateImage");
    image = { ref.device, handle };

    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(ref.device, handle, &requirements);
    memory = allocate(ref, requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    vkCheck(vkBindImageMemory(ref.device, handle, memory.get(), 0), "vkBindImageMemory");

    const VkImageViewType type = info.imageType == VK_IMAGE_TYPE_3D ? VK_IMAGE_VIEW_TYPE_3D
                                 : info.arrayLayers > 1             ? VK_IMAGE_VIEW_TYPE_2D_ARRAY
                                                                    : VK_IMAGE_VIEW_TYPE_2D;
    imageView = createImageView(ref.device, handle, type, info.format,
                                { .aspectMask = aspect, .levelCount = info.mipLevels, .layerCount = info.arrayLayers });
}

UniqueImageView createImageView(VkDevice device, VkImage image, VkImageViewType type, VkFormat format, const VkImageSubresourceRange& range)
{
    const VkImageViewCreateInfo info{
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = image, .viewType = type, .format = format, .subresourceRange = range
    };
    VkImageView view{};
    vkCheck(vkCreateImageView(device, &info, nullptr, &view), "vkCreateImageView");
    return { device, view };
}

UniqueDescriptorSetLayout createDescriptorSetLayout(VkDevice device, std::span<const VkDescriptorSetLayoutBinding> bindings)
{
    const VkDescriptorSetLayoutCreateInfo info{ .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                                                .bindingCount = static_cast<std::uint32_t>(bindings.size()),
                                                .pBindings = bindings.data() };
    VkDescriptorSetLayout layout{};
    vkCheck(vkCreateDescriptorSetLayout(device, &info, nullptr, &layout), "vkCreateDescriptorSetLayout");
    return { device, layout };
}

UniqueDescriptorPool createDescriptorPool(VkDevice device, std::uint32_t maxSets, std::span<const VkDescriptorPoolSize> sizes)
{
    const VkDescriptorPoolCreateInfo info{ .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
                                           .maxSets = maxSets,
                                           .poolSizeCount = static_cast<std::uint32_t>(sizes.size()),
                                           .pPoolSizes = sizes.data() };
    VkDescriptorPool pool{};
    vkCheck(vkCreateDescriptorPool(device, &info, nullptr, &pool), "vkCreateDescriptorPool");
    return { device, pool };
}

VkDescriptorSet allocateDescriptorSet(VkDevice device, VkDescriptorPool pool, VkDescriptorSetLayout layout)
{
    const VkDescriptorSetAllocateInfo info{
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = pool, .descriptorSetCount = 1, .pSetLayouts = &layout
    };
    VkDescriptorSet set{};
    vkCheck(vkAllocateDescriptorSets(device, &info, &set), "vkAllocateDescriptorSets");
    return set;
}
}
