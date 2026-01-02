#include "BiomeTintMap.hpp"

#include "VulkanCheck.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Engine::Gfx {
namespace {
constexpr int kRecentreTexels = 16;

int wrap(int texel) noexcept
{
    const int size = static_cast<int>(BiomeTintMap::kSize);
    return ((texel % size) + size) % size;
}
}

BiomeTintMap::BiomeTintMap(VulkanContext& context) : context(context)
{
    const VkImageCreateInfo info{ .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                  .imageType = VK_IMAGE_TYPE_2D,
                                  .format = VK_FORMAT_R8G8B8A8_UNORM,
                                  .extent = { kSize, kSize, 1 },
                                  .mipLevels = 1,
                                  .arrayLayers = kLayers,
                                  .samples = VK_SAMPLE_COUNT_1_BIT,
                                  .tiling = VK_IMAGE_TILING_OPTIMAL,
                                  .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT };
    image = Image(context.deviceRef(), info, VK_IMAGE_ASPECT_COLOR_BIT);

    const VkSamplerCreateInfo samplerInfo{ .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                                           .magFilter = VK_FILTER_LINEAR,
                                           .minFilter = VK_FILTER_LINEAR,
                                           .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
                                           .addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .maxLod = 0.0f };
    VkSampler handle{};
    vkCheck(vkCreateSampler(context.device(), &samplerInfo, nullptr, &handle), "vkCreateSampler(biome tint)");
    textureSampler = { context.device(), handle };

    constexpr VkDeviceSize bytes = static_cast<VkDeviceSize>(kSize) * kSize * kLayers * 4;
    for (Buffer& buffer : staging)
        buffer = Buffer(context.deviceRef(), bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    for (std::vector<Factor>& layer : texels)
        layer.assign(static_cast<std::size_t>(kSize) * kSize, Factor{ 1.0f, 1.0f, 1.0f });
}

void BiomeTintMap::fill(const Voxel::TerrainModel& terrain, int newOriginX, int newOriginZ)
{
    const int size = static_cast<int>(kSize);
    const auto held = [&](int tx, int tz) {
        return filled && tx >= originX && tx < originX + size && tz >= originZ && tz < originZ + size;
    };
    for (int tz = newOriginZ; tz < newOriginZ + size; ++tz) {
        for (int tx = newOriginX; tx < newOriginX + size; ++tx) {
            if (held(tx, tz))
                continue;
            const Voxel::BiomeTint tint = Voxel::cellTint(terrain, tx * kBlocksPerTexel, tz * kBlocksPerTexel);
            const std::size_t at = static_cast<std::size_t>(wrap(tz)) * kSize + static_cast<std::size_t>(wrap(tx));
            texels[0][at] = tint.vegetation;
            texels[1][at] = tint.water;
        }
    }
    originX = newOriginX;
    originZ = newOriginZ;
    filled = true;
}

void BiomeTintMap::pack(std::byte* destination) const
{
    const int size = static_cast<int>(kSize);
    for (std::uint32_t layer = 0; layer < kLayers; ++layer) {
        for (int z = 0; z < size; ++z) {
            for (int x = 0; x < size; ++x) {
                Factor sum{ 0.0f, 0.0f, 0.0f };
                for (int dz = -1; dz <= 1; ++dz) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const Factor& factor =
                            texels[layer][static_cast<std::size_t>(wrap(z + dz)) * kSize + static_cast<std::size_t>(wrap(x + dx))];
                        for (int c = 0; c < 3; ++c)
                            sum[static_cast<std::size_t>(c)] += factor[static_cast<std::size_t>(c)];
                    }
                }
                for (int c = 0; c < 3; ++c) {
                    const float value = std::clamp(sum[static_cast<std::size_t>(c)] / 9.0f / Voxel::kTintScale, 0.0f, 1.0f);
                    *destination++ = static_cast<std::byte>(std::lround(value * 255.0f));
                }
                *destination++ = std::byte{ 255 };
            }
        }
    }
}

void BiomeTintMap::update(VkCommandBuffer cmd, std::uint32_t slot, const Voxel::TerrainModel& terrain, double worldX, double worldZ)
{
    const int size = static_cast<int>(kSize);
    const int centreX = static_cast<int>(std::floor(worldX / kBlocksPerTexel));
    const int centreZ = static_cast<int>(std::floor(worldZ / kBlocksPerTexel));
    if (filled && std::abs(centreX - (originX + size / 2)) <= kRecentreTexels &&
        std::abs(centreZ - (originZ + size / 2)) <= kRecentreTexels)
        return;

    fill(terrain, centreX - size / 2, centreZ - size / 2);
    Buffer& buffer = staging[slot];
    pack(buffer.mapped());

    VkImageMemoryBarrier2 barrier{ .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
                                   .srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                                   .srcAccessMask = 0,
                                   .dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
                                   .dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                   .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                                   .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                   .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                   .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                   .image = image.handle(),
                                   .subresourceRange = {
                                       .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .levelCount = 1, .layerCount = kLayers } };
    context.barrier(cmd, { &barrier, 1 });

    const VkBufferImageCopy region{
        .bufferOffset = 0,
        .imageSubresource = { .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .mipLevel = 0, .baseArrayLayer = 0, .layerCount = kLayers },
        .imageExtent = { kSize, kSize, 1 }
    };
    vkCmdCopyBufferToImage(cmd, buffer.handle(), image.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    context.barrier(cmd, { &barrier, 1 });
}
}
