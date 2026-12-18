#include "ShadowMap.hpp"

#include "VulkanCheck.hpp"

namespace Engine::Gfx {

ShadowMap::ShadowMap(VulkanContext& context, std::uint32_t resolution) : context(context), size(resolution)
{
    const VkImageCreateInfo imageInfo{ .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                       .imageType = VK_IMAGE_TYPE_2D,
                                       .format = kDepthFormat,
                                       .extent = { size, size, 1 },
                                       .mipLevels = 1,
                                       .arrayLayers = Render::kShadowCascadeCount,
                                       .samples = VK_SAMPLE_COUNT_1_BIT,
                                       .tiling = VK_IMAGE_TILING_OPTIMAL,
                                       .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT };
    image = Image(context.deviceRef(), imageInfo, VK_IMAGE_ASPECT_DEPTH_BIT);
    context.name(image.handle(), "shadow cascades");

    for (std::uint32_t layer = 0; layer < Render::kShadowCascadeCount; ++layer)
        layerViews[layer] =
            createImageView(context.device(), image.handle(), VK_IMAGE_VIEW_TYPE_2D, kDepthFormat,
                            { .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT, .levelCount = 1, .baseArrayLayer = layer, .layerCount = 1 });

    // The shaders compare a reference depth against the map in the sampler itself. With linear filtering that
    // gives four depth comparisons blended by the sampler, which is what the soft shadow edge is made of. A
    // device that cannot filter depth this way still shadows, with harder edges.
    VkFormatProperties depthProperties{};
    vkGetPhysicalDeviceFormatProperties(context.physicalDevice(), kDepthFormat, &depthProperties);
    const bool linearFilter = (depthProperties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) != 0;
    const VkFilter filter = linearFilter ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    const VkSamplerCreateInfo samplerInfo{ .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                                           .magFilter = filter,
                                           .minFilter = filter,
                                           .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
                                           .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                           .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                           .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                           .compareEnable = VK_TRUE,
                                           .compareOp = VK_COMPARE_OP_LESS_OR_EQUAL,
                                           .maxLod = 0.0f };
    VkSampler handle{};
    vkCheck(vkCreateSampler(context.device(), &samplerInfo, nullptr, &handle), "vkCreateSampler");
    comparisonSampler = { context.device(), handle };
}

void ShadowMap::render(VkCommandBuffer cmd, const std::function<void(std::uint32_t cascade)>& drawCasters)
{
    // Every layer is cleared, so the previous contents can be discarded. The
    // source stage must wait for any previous reads before we can write.
    VkImageMemoryBarrier2 barrier{
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
        .srcAccessMask = VK_ACCESS_2_MEMORY_READ_BIT,
        .dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
        .dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = image.handle(),
        .subresourceRange = { .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT, .levelCount = 1, .layerCount = Render::kShadowCascadeCount }
    };
    context.barrier(cmd, { &barrier, 1 });

    const VkViewport viewport{ 0.0f, 0.0f, float(size), float(size), 0.0f, 1.0f };
    const VkRect2D scissor{ { 0, 0 }, { size, size } };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    for (std::uint32_t cascade = 0; cascade < Render::kShadowCascadeCount; ++cascade) {
        const VkRenderingAttachmentInfo depth{ .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                               .imageView = layerViews[cascade].get(),
                                               .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                                               .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                                               .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
                                               .clearValue = { .depthStencil = { 1.0f, 0 } } };
        const VkRenderingInfo rendering{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = scissor, .layerCount = 1, .pDepthAttachment = &depth
        };
        context.beginRendering(cmd, rendering);
        drawCasters(cascade);
        context.endRendering(cmd);
    }

    // Transition to read-only for shader sampling
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    context.barrier(cmd, { &barrier, 1 });
}

}  // namespace Engine::Gfx
