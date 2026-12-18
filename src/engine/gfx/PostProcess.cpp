#include "PostProcess.hpp"

#include "VulkanCheck.hpp"
#include "engine/core/Log.hpp"
#include "engine/render/ShaderInterface.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

namespace Engine::Gfx {

namespace {

constexpr float kBloomThreshold = 1.0f;
constexpr float kBloomKnee = 0.5f;

// The largest count that the player asked for and that the device can render and resolve
// for both the HDR colour and the depth target.
VkSampleCountFlagBits chooseSampleCount(const VulkanContext& context, int requested)
{
    const VkPhysicalDeviceLimits& limits = context.limits();
    VkSampleCountFlags supported = limits.framebufferColorSampleCounts & limits.framebufferDepthSampleCounts;

    // The limits are for the common formats; the formats in use may allow fewer.
    const auto restrictTo = [&](VkFormat format, VkImageUsageFlags usage) {
        VkImageFormatProperties properties{};
        const VkResult result = vkGetPhysicalDeviceImageFormatProperties(context.physicalDevice(), format, VK_IMAGE_TYPE_2D,
                                                                         VK_IMAGE_TILING_OPTIMAL, usage, 0, &properties);
        supported &= result == VK_SUCCESS ? properties.sampleCounts : VkSampleCountFlags{ VK_SAMPLE_COUNT_1_BIT };
    };
    restrictTo(PostProcess::kHdrFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    restrictTo(kDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);

    for (const VkSampleCountFlagBits candidate :
         { VK_SAMPLE_COUNT_8_BIT, VK_SAMPLE_COUNT_4_BIT, VK_SAMPLE_COUNT_2_BIT, VK_SAMPLE_COUNT_1_BIT }) {
        if (static_cast<int>(candidate) <= requested && (supported & candidate))
            return candidate;
    }
    return VK_SAMPLE_COUNT_1_BIT;
}

VkExtent2D scaled(VkExtent2D window, float scale)
{
    const auto apply = [&](std::uint32_t size) {
        return std::max<std::uint32_t>(1, static_cast<std::uint32_t>(std::lround(static_cast<double>(size) * static_cast<double>(scale))));
    };
    return { apply(window.width), apply(window.height) };
}

VkImageCreateInfo colorImageInfo(VkExtent2D extent, VkSampleCountFlagBits samples, VkImageUsageFlags usage)
{
    return { .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
             .imageType = VK_IMAGE_TYPE_2D,
             .format = PostProcess::kHdrFormat,
             .extent = { extent.width, extent.height, 1 },
             .mipLevels = 1,
             .arrayLayers = 1,
             .samples = samples,
             .tiling = VK_IMAGE_TILING_OPTIMAL,
             .usage = usage };
}

VkImageMemoryBarrier2 imageBarrier(VkImage image,
                                   VkImageAspectFlags aspect,
                                   VkPipelineStageFlags2 srcStage,
                                   VkAccessFlags2 srcAccess,
                                   VkPipelineStageFlags2 dstStage,
                                   VkAccessFlags2 dstAccess,
                                   VkImageLayout oldLayout,
                                   VkImageLayout newLayout)
{
    return { .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
             .srcStageMask = srcStage,
             .srcAccessMask = srcAccess,
             .dstStageMask = dstStage,
             .dstAccessMask = dstAccess,
             .oldLayout = oldLayout,
             .newLayout = newLayout,
             .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
             .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
             .image = image,
             .subresourceRange = { aspect, 0, 1, 0, 1 } };
}

constexpr VkPipelineStageFlags2 kColorStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
constexpr VkPipelineStageFlags2 kFragmentStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
constexpr VkAccessFlags2 kColorWrite = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
constexpr VkAccessFlags2 kColorReadWrite = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;

void setViewport(VkCommandBuffer cmd, VkExtent2D extent)
{
    const VkViewport viewport{ 0.0f, 0.0f, float(extent.width), float(extent.height), 0.0f, 1.0f };
    const VkRect2D scissor{ { 0, 0 }, extent };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

}  // namespace

PostProcess::PostProcess(VulkanContext& context, const GraphicsSettings& settings) : context(context), settings(settings)
{
    const VkDevice device = context.device();

    const VkSamplerCreateInfo samplerInfo{ .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                                           .magFilter = VK_FILTER_LINEAR,
                                           .minFilter = VK_FILTER_LINEAR,
                                           .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
                                           .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                           .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                           .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                           .maxLod = 0.0f };
    VkSampler samplerHandle{};
    vkCheck(vkCreateSampler(device, &samplerInfo, nullptr, &samplerHandle), "vkCreateSampler");
    sampler = { device, samplerHandle };

    const std::array<VkDescriptorSetLayoutBinding, 2> bindings{ {
        { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
        { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
    } };
    setLayout = createDescriptorSetLayout(device, bindings);

    const VkDescriptorSetLayout setLayoutHandle = setLayout.get();
    const VkPushConstantRange push{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Render::PostPush) };
    layout = createLayout(device, std::span(&setLayoutHandle, 1), push);

    // Two sets per bloom level, plus the two composite sets, with two samplers each.
    const std::uint32_t setCount = 2 * kMaxBloomLevels + 2;
    const VkDescriptorPoolSize poolSize{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, setCount * 2 };
    descriptorPool = createDescriptorPool(device, setCount, std::span(&poolSize, 1));
    context.name(samplerHandle, "post sampler");

    resize();
    rebuildPipelines();
}

void PostProcess::rebuildPipelines()
{
    const auto fullscreen = [&](const char* fragment, VkFormat format, Blend blend) {
        return createPipeline(context, { .vertexShader = "fullscreen.vert",
                                         .fragmentShader = fragment,
                                         .layout = layout.get(),
                                         .colorFormat = format,
                                         .blend = blend,
                                         .writeAlpha = false });
    };
    downPipeline = fullscreen("bloom_down.frag", kHdrFormat, Blend::None);
    upPipeline = fullscreen("bloom_up.frag", kHdrFormat, Blend::Additive);
    compositePipeline = fullscreen("composite.frag", context.colorFormat(), Blend::None);
}

void PostProcess::resize()
{
    createTargets();
    writeDescriptors();
}

void PostProcess::createTargets()
{
    windowSize = context.extent();
    sceneSize = scaled(windowSize, settings.renderScale);
    sampleCount = chooseSampleCount(context, settings.msaaSamples);

    const VkImageCreateInfo depthInfo{ .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                       .imageType = VK_IMAGE_TYPE_2D,
                                       .format = kDepthFormat,
                                       .extent = { sceneSize.width, sceneSize.height, 1 },
                                       .mipLevels = 1,
                                       .arrayLayers = 1,
                                       .samples = sampleCount,
                                       .tiling = VK_IMAGE_TILING_OPTIMAL,
                                       .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT };
    depth = Image(context.deviceRef(), depthInfo, VK_IMAGE_ASPECT_DEPTH_BIT);
    context.name(depth.handle(), "scene depth");

    msaaColor = Image();
    if (sampleCount != VK_SAMPLE_COUNT_1_BIT) {
        msaaColor = Image(context.deviceRef(), colorImageInfo(sceneSize, sampleCount, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT),
                          VK_IMAGE_ASPECT_COLOR_BIT);
        context.name(msaaColor.handle(), "scene colour (multisampled)");
    }
    resolved = Image(context.deviceRef(),
                     colorImageInfo(sceneSize, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
                     VK_IMAGE_ASPECT_COLOR_BIT);
    context.name(resolved.handle(), "scene colour (resolved)");

    // Each level is half the size of the one before, starting at half the scene.
    bloomLevels.clear();
    if (settings.bloom) {
        const std::uint32_t smallest = std::min(sceneSize.width, sceneSize.height);
        const std::uint32_t possible = smallest > 8 ? static_cast<std::uint32_t>(std::bit_width(smallest)) - 3 : 1;
        const std::uint32_t count = std::clamp(possible, 1u, kMaxBloomLevels);
        VkExtent2D extent = sceneSize;
        for (std::uint32_t i = 0; i < count; ++i) {
            extent = { std::max(1u, extent.width / 2), std::max(1u, extent.height / 2) };
            BloomLevel level;
            level.extent = extent;
            level.image =
                Image(context.deviceRef(),
                      colorImageInfo(extent, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
                      VK_IMAGE_ASPECT_COLOR_BIT);
            context.name(level.image.handle(), "bloom level");
            bloomLevels.push_back(std::move(level));
        }
    }
}

void PostProcess::writeDescriptors()
{
    // The old sets belong to images that no longer exist; start from an empty pool.
    vkCheck(vkResetDescriptorPool(context.device(), descriptorPool.get(), 0), "vkResetDescriptorPool");
    downSets.clear();
    upSets.clear();

    const auto makeSet = [&](VkImageView first, VkImageView second) {
        const VkDescriptorSet set = allocateDescriptorSet(context.device(), descriptorPool.get(), setLayout.get());
        const std::array<VkDescriptorImageInfo, 2> images{ {
            { sampler.get(), first, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { sampler.get(), second, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        } };
        const std::array<VkWriteDescriptorSet, 2> writes{ {
            { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
              .dstSet = set,
              .dstBinding = 0,
              .descriptorCount = 1,
              .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
              .pImageInfo = &images[0] },
            { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
              .dstSet = set,
              .dstBinding = 1,
              .descriptorCount = 1,
              .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
              .pImageInfo = &images[1] },
        } };
        vkUpdateDescriptorSets(context.device(), static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
        return set;
    };

    const VkImageView scene = resolved.view();
    // The second binding is only read by the composite; the others get the first image again.
    for (std::size_t i = 0; i < bloomLevels.size(); ++i) {
        const VkImageView source = i == 0 ? scene : bloomLevels[i - 1].image.view();
        downSets.push_back(makeSet(source, source));
    }
    for (std::size_t i = 0; i + 1 < bloomLevels.size(); ++i) {
        const VkImageView source = bloomLevels[i + 1].image.view();
        upSets.push_back(makeSet(source, source));
    }
    compositePlainSet = makeSet(scene, scene);
    compositeSet = bloomLevels.empty() ? compositePlainSet : makeSet(scene, bloomLevels.front().image.view());
}

void PostProcess::beginScene(VkCommandBuffer cmd, const VkClearColorValue& clearColor)
{
    const bool multisampled = sampleCount != VK_SAMPLE_COUNT_1_BIT;

    // The targets are shared by the frames in flight and cleared, so the old contents
    // are dropped; the stages name how the previous frame used them.
    constexpr VkPipelineStageFlags2 kDepthStages =
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    std::array<VkImageMemoryBarrier2, 3> barriers{
        imageBarrier(depth.handle(), VK_IMAGE_ASPECT_DEPTH_BIT, kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, kDepthStages,
                     VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                     VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL),
        // The bloom and the composite of the previous frame read it.
        imageBarrier(resolved.handle(), VK_IMAGE_ASPECT_COLOR_BIT, kColorStage | kFragmentStage, kColorWrite, kColorStage, kColorReadWrite,
                     VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL),
        multisampled ? imageBarrier(msaaColor.handle(), VK_IMAGE_ASPECT_COLOR_BIT, kColorStage, kColorWrite, kColorStage, kColorReadWrite,
                                    VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL)
                     : VkImageMemoryBarrier2{},
    };
    context.barrier(cmd, std::span(barriers).first(multisampled ? 3 : 2));

    // With multisampling the scene goes into the multisampled target and is averaged
    // into the resolved one at the end of the pass; the samples are then not needed.
    VkRenderingAttachmentInfo colorAttachment{ .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                               .imageView = resolved.view(),
                                               .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                               .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                                               .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
                                               .clearValue = { .color = clearColor } };
    if (multisampled) {
        colorAttachment.imageView = msaaColor.view();
        colorAttachment.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        colorAttachment.resolveImageView = resolved.view();
        colorAttachment.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    }
    const VkRenderingAttachmentInfo depthAttachment{ .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                                     .imageView = depth.view(),
                                                     .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                                                     .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                                                     .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                                                     .clearValue = { .depthStencil = { 1.0f, 0 } } };
    const VkRenderingInfo rendering{ .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                                     .renderArea = { { 0, 0 }, sceneSize },
                                     .layerCount = 1,
                                     .colorAttachmentCount = 1,
                                     .pColorAttachments = &colorAttachment,
                                     .pDepthAttachment = &depthAttachment };
    context.beginRendering(cmd, rendering);
    setViewport(cmd, sceneSize);
}

void PostProcess::endScene(VkCommandBuffer cmd)
{
    context.endRendering(cmd);
    barrierToSampled(cmd, resolved.handle());
}

void PostProcess::barrierToSampled(VkCommandBuffer cmd, VkImage image) const
{
    const VkImageMemoryBarrier2 barrier =
        imageBarrier(image, VK_IMAGE_ASPECT_COLOR_BIT, kColorStage, kColorWrite, kFragmentStage, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    context.barrier(cmd, { &barrier, 1 });
}

void PostProcess::recordBloom(VkCommandBuffer cmd)
{
    if (bloomLevels.empty())
        return;
    context.beginLabel(cmd, "bloom");

    // The previous frame read every level in the composite or in a later level. The old
    // contents are not needed: the downsampling overwrites each level completely.
    std::vector<VkImageMemoryBarrier2>& toTargets = bloomBarriers;
    toTargets.clear();
    for (const BloomLevel& level : bloomLevels)
        toTargets.push_back(imageBarrier(level.image.handle(), VK_IMAGE_ASPECT_COLOR_BIT, kColorStage | kFragmentStage, kColorWrite,
                                         kColorStage, kColorReadWrite, VK_IMAGE_LAYOUT_UNDEFINED,
                                         VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL));
    context.barrier(cmd, toTargets);

    const auto draw = [&](std::size_t target, VkPipeline pipeline, VkDescriptorSet set, VkExtent2D sourceExtent, bool load,
                          bool prefilter) {
        const BloomLevel& level = bloomLevels[target];
        const VkRenderingAttachmentInfo attachment{ .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                                    .imageView = level.image.view(),
                                                    .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                                    .loadOp = load ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                                    .storeOp = VK_ATTACHMENT_STORE_OP_STORE };
        const VkRenderingInfo rendering{ .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                                         .renderArea = { { 0, 0 }, level.extent },
                                         .layerCount = 1,
                                         .colorAttachmentCount = 1,
                                         .pColorAttachments = &attachment };
        context.beginRendering(cmd, rendering);
        setViewport(cmd, level.extent);
        const Render::PostPush push{ .texelSize = { 1.0f / float(sourceExtent.width), 1.0f / float(sourceExtent.height) },
                                     .threshold = kBloomThreshold,
                                     .knee = kBloomKnee,
                                     .prefilter = prefilter ? 1u : 0u };
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout.get(), 0, 1, &set, 0, nullptr);
        vkCmdPushConstants(cmd, layout.get(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        context.endRendering(cmd);
        barrierToSampled(cmd, level.image.handle());
    };

    for (std::size_t i = 0; i < bloomLevels.size(); ++i)
        draw(i, downPipeline.get(), downSets[i], i == 0 ? sceneSize : bloomLevels[i - 1].extent, false, i == 0);

    // Back up the chain, adding each level to the larger one. That level was last read by the
    // downsampling of the next one, so it goes back to being a target with its contents kept.
    for (std::size_t i = bloomLevels.size() - 1; i-- > 0;) {
        const VkImageMemoryBarrier2 barrier =
            imageBarrier(bloomLevels[i].image.handle(), VK_IMAGE_ASPECT_COLOR_BIT, kColorStage | kFragmentStage, kColorWrite, kColorStage,
                         kColorReadWrite, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        context.barrier(cmd, { &barrier, 1 });
        draw(i, upPipeline.get(), upSets[i], bloomLevels[i + 1].extent, true, false);
    }
    context.endLabel(cmd);
}

void PostProcess::beginComposite(VkCommandBuffer cmd, const Frame& frame, const CompositeParams& params)
{
    // The acquire semaphore is waited for at the colour output stage; every pixel is
    // written below, so the old contents of the image are dropped.
    const VkImageMemoryBarrier2 toTarget =
        imageBarrier(frame.colorImage, VK_IMAGE_ASPECT_COLOR_BIT, kColorStage, 0, kColorStage, kColorReadWrite, VK_IMAGE_LAYOUT_UNDEFINED,
                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    context.barrier(cmd, { &toTarget, 1 });

    const VkExtent2D extent = context.extent();
    const VkRenderingAttachmentInfo attachment{ .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                                .imageView = frame.colorView,
                                                .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                                .loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                                .storeOp = VK_ATTACHMENT_STORE_OP_STORE };
    const VkRenderingInfo rendering{ .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                                     .renderArea = { { 0, 0 }, extent },
                                     .layerCount = 1,
                                     .colorAttachmentCount = 1,
                                     .pColorAttachments = &attachment };
    context.beginRendering(cmd, rendering);
    setViewport(cmd, extent);

    context.beginLabel(cmd, "composite");
    const bool bloom = params.bloom && bloomEnabled() && params.debugView == 0;
    const VkDescriptorSet set = bloom ? compositeSet : compositePlainSet;
    const Render::PostPush push{ .texelSize = { 1.0f / float(sceneSize.width), 1.0f / float(sceneSize.height) },
                                 .bloomStrength = bloom ? settings.bloomStrength : 0.0f,
                                 .vignette = settings.vignette,
                                 .debugView = params.debugView,
                                 .manualSrgb = params.manualSrgb ? 1u : 0u,
                                 .time = params.timeSeconds };
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compositePipeline.get());
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout.get(), 0, 1, &set, 0, nullptr);
    vkCmdPushConstants(cmd, layout.get(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    context.endLabel(cmd);
}

void PostProcess::endComposite(VkCommandBuffer cmd, const Frame& frame)
{
    context.endRendering(cmd);

    // Presentation waits on the submit semaphore; naming a stage here makes the
    // layout transition happen before that semaphore signals.
    const VkImageMemoryBarrier2 toPresent = imageBarrier(frame.colorImage, VK_IMAGE_ASPECT_COLOR_BIT, kColorStage, kColorWrite, kColorStage,
                                                         0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    context.barrier(cmd, { &toPresent, 1 });
}

}  // namespace Engine::Gfx
