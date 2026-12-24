#include "BiomeTintMap.hpp"

#include "VulkanCheck.hpp"

#include <span>
#include <vector>

namespace Engine::Gfx {
namespace {
using Field = Voxel::BiomeTintField;
constexpr std::uint32_t kSize = Field::kSize;
constexpr std::uint32_t kLayers = Field::kLayers;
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

    for (Buffer& buffer : staging)
        buffer = Buffer(context.deviceRef(), Field::kImageBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
}

void BiomeTintMap::update(VkCommandBuffer cmd, std::uint32_t slot, const Voxel::TerrainModel& terrain, double worldX, double worldZ)
{
    const std::vector<Field::Region> changed = field.follow(terrain, worldX, worldZ);
    if (changed.empty())
        return;

    Buffer& buffer = staging[slot];
    std::vector<VkBufferImageCopy> copies;
    copies.reserve(changed.size());
    for (const Field::Region& region : changed) {
        field.pack(std::span<std::byte, Field::kImageBytes>(buffer.mapped(), Field::kImageBytes), region);
        copies.push_back({ .bufferOffset = Field::offsetOf(0, region.x, region.z),
                           .bufferRowLength = kSize,
                           .bufferImageHeight = kSize,
                           .imageSubresource = { .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .layerCount = kLayers },
                           .imageOffset = { region.x, region.z, 0 },
                           .imageExtent = { static_cast<std::uint32_t>(region.width), static_cast<std::uint32_t>(region.depth), 1 } });
    }

    VkImageMemoryBarrier2 barrier{ .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
                                   .srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                                   .srcAccessMask = 0,
                                   .dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
                                   .dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                   .oldLayout = uploaded ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                                   .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                   .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                   .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                   .image = image.handle(),
                                   .subresourceRange = {
                                       .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .levelCount = 1, .layerCount = kLayers } };
    context.barrier(cmd, { &barrier, 1 });

    vkCmdCopyBufferToImage(cmd, buffer.handle(), image.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           static_cast<std::uint32_t>(copies.size()), copies.data());

    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    context.barrier(cmd, { &barrier, 1 });
    uploaded = true;
}
}
