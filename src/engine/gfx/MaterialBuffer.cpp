#include "MaterialBuffer.hpp"

#include "engine/render/MaterialPacking.hpp"

namespace Engine::Gfx {
MaterialBuffer::MaterialBuffer(VulkanContext& context)
{
    const VkDevice device = context.device();

    const VkDescriptorSetLayoutBinding binding{
        .binding = 0, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT
    };
    layout = createDescriptorSetLayout(device, { &binding, 1 });

    const VkDescriptorPoolSize poolSize{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1 };
    pool = createDescriptorPool(device, 1, { &poolSize, 1 });
    descriptor = allocateDescriptorSet(device, pool.get(), layout.get());

    const Render::MaterialBlock block = Render::packMaterials();
    buffer = Buffer(context.deviceRef(), sizeof(Render::MaterialBlock), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    buffer.write(&block, sizeof(block));

    const VkDescriptorBufferInfo info{ buffer.handle(), 0, sizeof(Render::MaterialBlock) };
    const VkWriteDescriptorSet write{ .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                                      .dstSet = descriptor,
                                      .dstBinding = 0,
                                      .descriptorCount = 1,
                                      .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                                      .pBufferInfo = &info };
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
}
}
