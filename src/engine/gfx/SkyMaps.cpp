#include "SkyMaps.hpp"

#include "Commands.hpp"
#include "Pipelines.hpp"
#include "VulkanCheck.hpp"

#include <array>

namespace Engine::Gfx {
namespace {
constexpr std::uint32_t kSize = 256;
constexpr std::uint32_t kLevels = 6;
constexpr VkFormat kReflectionFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr VkFormat kCloudShadeFormat = VK_FORMAT_R8_UNORM;

VkImageSubresourceRange levels(std::uint32_t first, std::uint32_t count)
{
    return { VK_IMAGE_ASPECT_COLOR_BIT, first, count, 0, 1 };
}
}

SkyMaps::SkyMaps(VulkanContext& context) : context(context)
{
    constexpr VkImageUsageFlags kTarget = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    reflection =
        Image(context.deviceRef(),
              imageInfo({ kSize, kSize }, kReflectionFormat, kTarget | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                        VK_SAMPLE_COUNT_1_BIT, kLevels),
              VK_IMAGE_ASPECT_COLOR_BIT);
    context.name(reflection.handle(), "reflected sky");
    reflectionTop = createImageView(context.device(), reflection.handle(), VK_IMAGE_VIEW_TYPE_2D, kReflectionFormat, levels(0, 1));
    cloudShade = Image(context.deviceRef(), imageInfo({ kSize, kSize }, kCloudShadeFormat, kTarget), VK_IMAGE_ASPECT_COLOR_BIT);
    context.name(cloudShade.handle(), "cloud shade");

    const VkSamplerCreateInfo samplerInfo{ .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                                           .magFilter = VK_FILTER_LINEAR,
                                           .minFilter = VK_FILTER_LINEAR,
                                           .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
                                           .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                           .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                           .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                           .maxLod = VK_LOD_CLAMP_NONE };
    VkSampler handle{};
    vkCheck(vkCreateSampler(context.device(), &samplerInfo, nullptr, &handle), "vkCreateSampler(sky maps)");
    textureSampler = { context.device(), handle };
}

void SkyMaps::createPipelines(VkDescriptorSetLayout frameSet)
{
    layout = createLayout(context.device(), { &frameSet, 1 }, {});
    reflectionPipeline = createPipeline(
        context,
        { .vertexShader = "fullscreen.vert", .fragmentShader = "sky_map.frag", .layout = layout.get(), .colorFormat = kReflectionFormat });
    cloudShadePipeline = createPipeline(context, { .vertexShader = "fullscreen.vert",
                                                   .fragmentShader = "cloud_shadow.frag",
                                                   .layout = layout.get(),
                                                   .colorFormat = kCloudShadeFormat });
}

void SkyMaps::draw(VkCommandBuffer cmd, VkPipeline pipeline, VkDescriptorSet frameSet, VkImageView target)
{
    constexpr VkExtent2D extent{ kSize, kSize };
    const VkRenderingAttachmentInfo attachment = colorAttachment(target, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
    const VkRenderingInfo rendering{ .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                                     .renderArea = { { 0, 0 }, extent },
                                     .layerCount = 1,
                                     .colorAttachmentCount = 1,
                                     .pColorAttachments = &attachment };
    context.beginRendering(cmd, rendering);
    setViewport(cmd, extent);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout.get(), 0, 1, &frameSet, 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    context.endRendering(cmd);
}

void SkyMaps::blurReflection(VkCommandBuffer cmd)
{
    const VkImageMemoryBarrier2 drawn = transition(reflection.handle(), kAsColorTarget, kAsCopySource, levels(0, 1));
    context.barrier(cmd, { &drawn, 1 });
    for (std::uint32_t level = 1; level < kLevels; ++level) {
        const auto from = static_cast<std::int32_t>(kSize >> (level - 1));
        const auto to = static_cast<std::int32_t>(kSize >> level);
        const VkImageBlit blit{ .srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1 },
                                .srcOffsets = { { 0, 0, 0 }, { from, from, 1 } },
                                .dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1 },
                                .dstOffsets = { { 0, 0, 0 }, { to, to, 1 } } };
        vkCmdBlitImage(cmd, reflection.handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, reflection.handle(),
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
        const VkImageMemoryBarrier2 next = transition(reflection.handle(), kAsCopyTarget, kAsCopySource, levels(level, 1));
        context.barrier(cmd, { &next, 1 });
    }
}

void SkyMaps::record(VkCommandBuffer cmd, VkDescriptorSet frameSet)
{
    context.beginLabel(cmd, "sky maps");
    const std::array<VkImageMemoryBarrier2, 3> begin{
        transition(reflection.handle(), kDiscarded, kAsColorTarget, levels(0, 1)),
        transition(reflection.handle(), kDiscarded, kAsCopyTarget, levels(1, kLevels - 1)),
        transition(cloudShade.handle(), kDiscarded, kAsColorTarget),
    };
    context.barrier(cmd, begin);
    draw(cmd, cloudShadePipeline.get(), frameSet, cloudShade.view());
    draw(cmd, reflectionPipeline.get(), frameSet, reflectionTop.get());
    blurReflection(cmd);
    const std::array<VkImageMemoryBarrier2, 2> finished{ transition(reflection.handle(), kAsCopySource, kAsTexture),
                                                         transition(cloudShade.handle(), kAsColorTarget, kAsTexture) };
    context.barrier(cmd, finished);
    context.endLabel(cmd);
}
}
