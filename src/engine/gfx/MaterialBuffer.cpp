#include "MaterialBuffer.hpp"

#include "engine/render/MaterialPacking.hpp"

#include <span>

namespace Engine::Gfx {
MaterialBuffer::MaterialBuffer(VulkanContext& context, Uploader& uploader)
{
    const VkDevice device = context.device();

    const VkDescriptorSetLayoutBinding binding{
        .binding = 0, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT
    };
    layout = createDescriptorSetLayout(device, { &binding, 1 });

    const VkDescriptorPoolSize poolSize{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1 };
    pool = createDescriptorPool(device, 1, { &poolSize, 1 });
    descriptor = allocateDescriptorSet(device, pool.get(), layout.get());

    const Render::MaterialBlock block = Render::packMaterials();
    buffer = Buffer(context.deviceRef(), sizeof(block), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    context.name(buffer.handle(), "block material table");
    uploader.toBuffer(buffer.handle(), 0, std::as_bytes(std::span(&block, 1)));

    const VkDescriptorBufferInfo info{ buffer.handle(), 0, sizeof(block) };
    const VkWriteDescriptorSet write{ .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                                      .dstSet = descriptor,
                                      .dstBinding = 0,
                                      .descriptorCount = 1,
                                      .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                      .pBufferInfo = &info };
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
}
}
