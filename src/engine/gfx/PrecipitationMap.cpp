#include "PrecipitationMap.hpp"

#include "VulkanCheck.hpp"

#include <cmath>
#include <cstring>

namespace Engine::Gfx {
PrecipitationMap::PrecipitationMap(VulkanContext& context) : context(context)
{
    constexpr std::uint32_t kSize = Voxel::PrecipitationCeiling::kSize;
    const VkImageCreateInfo info{ .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                  .imageType = VK_IMAGE_TYPE_2D,
                                  .format = VK_FORMAT_R16_UNORM,
                                  .extent = { kSize, kSize, 1 },
                                  .mipLevels = 1,
                                  .arrayLayers = 1,
                                  .samples = VK_SAMPLE_COUNT_1_BIT,
                                  .tiling = VK_IMAGE_TILING_OPTIMAL,
                                  .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT };
    image = Image(context.deviceRef(), info, VK_IMAGE_ASPECT_COLOR_BIT);

    const VkSamplerCreateInfo samplerInfo{ .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                                           .magFilter = VK_FILTER_NEAREST,
                                           .minFilter = VK_FILTER_NEAREST,
                                           .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
                                           .addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .maxLod = 0.0f };
    VkSampler handle{};
    vkCheck(vkCreateSampler(context.device(), &samplerInfo, nullptr, &handle), "vkCreateSampler(precipitation)");
    textureSampler = { context.device(), handle };

    constexpr VkDeviceSize bytes = static_cast<VkDeviceSize>(kSize) * kSize * sizeof(std::uint16_t);
    for (Buffer& buffer : staging)
        buffer = Buffer(context.deviceRef(), bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
}

void PrecipitationMap::update(VkCommandBuffer cmd,
                              std::uint32_t slot,
                              const Voxel::ChunkManager& world,
                              double x,
                              double y,
                              double z,
                              bool active)
{
    bool changed = !uploaded;
    if (active) {
        changed |= world.read([&](Voxel::BlockView& blocks) {
            return ceiling.refresh([&blocks](int bx, int by, int bz) { return blocks.get(bx, by, bz); }, static_cast<int>(std::floor(x)),
                                   static_cast<int>(std::floor(y)), static_cast<int>(std::floor(z)), kColumnsPerFrame);
        });
    }
    if (!changed)
        return;
    Buffer& buffer = staging[slot];
    std::memcpy(buffer.mapped(), ceiling.texels().data(), ceiling.texels().size() * sizeof(std::uint16_t));

    VkImageMemoryBarrier2 barrier{ .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
                                   .srcStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                                   .srcAccessMask = 0,
                                   .dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
                                   .dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                   .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                                   .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                   .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                   .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                   .image = image.handle(),
                                   .subresourceRange = { .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .levelCount = 1, .layerCount = 1 } };
    context.barrier(cmd, { &barrier, 1 });

    const VkBufferImageCopy region{ .bufferOffset = 0,
                                    .imageSubresource = { .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .layerCount = 1 },
                                    .imageExtent = { Voxel::PrecipitationCeiling::kSize, Voxel::PrecipitationCeiling::kSize, 1 } };
    vkCmdCopyBufferToImage(cmd, buffer.handle(), image.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    context.barrier(cmd, { &barrier, 1 });
    uploaded = true;
}
}
