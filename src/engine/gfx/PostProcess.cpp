#include "PostProcess.hpp"

#include "Commands.hpp"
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
constexpr float kOcclusionRadius = 1.4f;
constexpr float kReflectionDistance = 96.0f;
constexpr float kHistoryWeight = 0.92f;
constexpr float kHistoryWeightPrecipitation = 0.80f;
constexpr std::uint32_t kEffectBindings = 5;
constexpr std::uint32_t kSceneBindings = 4;
constexpr ImageUse kAsDepthTarget{ kDepthStages, kDepthRead | kDepthWrite, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
constexpr ImageUse kAsReadableDepth{ kDepthStages | kFragmentStage, kDepthRead | kSampledRead,
                                     VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
constexpr ImageUse kResolvedDepth{ kDepthStages | kColorStage, kDepthRead | kDepthWrite | kColorReadWrite,
                                   VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
constexpr ImageUse kDiscardedDepth{ kDepthStages | kFragmentStage | kColorStage | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                                    kDepthWrite | kColorWrite | VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED };

VkSampleCountFlagBits chooseSampleCount(const VulkanContext& context, int requested)
{
    const VkPhysicalDeviceLimits& limits = context.limits();
    VkSampleCountFlags supported = limits.framebufferColorSampleCounts & limits.framebufferDepthSampleCounts;

    const auto restrictTo = [&](VkFormat format, VkImageUsageFlags usage) {
        VkImageFormatProperties properties{};
        const VkResult result = vkGetPhysicalDeviceImageFormatProperties(context.physicalDevice(), format, VK_IMAGE_TYPE_2D,
                                                                         VK_IMAGE_TILING_OPTIMAL, usage, 0, &properties);
        supported &= result == VK_SUCCESS ? properties.sampleCounts : VkSampleCountFlags{ VK_SAMPLE_COUNT_1_BIT };
    };
    restrictTo(PostProcess::kHdrFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    restrictTo(PostProcess::kDataFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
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

VkResolveModeFlagBits chooseDepthResolveMode(const VulkanContext& context)
{
    VkPhysicalDeviceDepthStencilResolveProperties resolve{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_STENCIL_RESOLVE_PROPERTIES };
    VkPhysicalDeviceProperties2 properties{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &resolve };
    vkGetPhysicalDeviceProperties2(context.physicalDevice(), &properties);
    return (resolve.supportedDepthResolveModes & VK_RESOLVE_MODE_MIN_BIT) ? VK_RESOLVE_MODE_MIN_BIT : VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
}

}

PostProcess::PostProcess(VulkanContext& context, const GraphicsSettings& settings, VkDescriptorSetLayout frameSet)
    : context(context), settings(settings), renderScale_(settings.renderScale), depthResolveMode(chooseDepthResolveMode(context))
{
    const VkDevice device = context.device();

    const auto makeSampler = [&](VkFilter filter, const char* name) {
        const VkSamplerCreateInfo samplerInfo{ .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                                               .magFilter = filter,
                                               .minFilter = filter,
                                               .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
                                               .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                               .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                               .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                               .maxLod = 0.0f };
        VkSampler handle{};
        vkCheck(vkCreateSampler(device, &samplerInfo, nullptr, &handle), "vkCreateSampler");
        context.name(handle, name);
        return UniqueSampler(device, handle);
    };
    sampler = makeSampler(VK_FILTER_LINEAR, "post sampler");
    pointSampler = makeSampler(VK_FILTER_NEAREST, "post point sampler");

    const std::array<VkDescriptorSetLayoutBinding, 2> bindings{ {
        { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
        { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
    } };
    setLayout = createDescriptorSetLayout(device, bindings);

    std::array<VkDescriptorSetLayoutBinding, kEffectBindings> effectBindings{};
    for (std::uint32_t i = 0; i < kEffectBindings; ++i)
        effectBindings[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    effectSetLayout = createDescriptorSetLayout(device, effectBindings);

    std::array<VkDescriptorSetLayoutBinding, kSceneBindings> sceneBindings{};
    for (std::uint32_t i = 0; i < kSceneBindings; ++i)
        sceneBindings[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    sceneLayout = createDescriptorSetLayout(device, sceneBindings);

    const VkDescriptorSetLayout setLayoutHandle = setLayout.get();
    const VkPushConstantRange push{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Render::PostPush) };
    layout = createLayout(device, std::span(&setLayoutHandle, 1), push);

    const std::array<VkDescriptorSetLayout, 2> effectSets{ frameSet, effectSetLayout.get() };
    const VkPushConstantRange effectPush{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Render::EffectPush) };
    effectLayout = createLayout(device, effectSets, effectPush);

    const std::uint32_t setCount = 2 * kMaxBloomLevels + 3 * SourceCount + 16;
    const VkDescriptorPoolSize poolSize{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, setCount * kEffectBindings };
    descriptorPool = createDescriptorPool(device, setCount, std::span(&poolSize, 1));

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
                                         .blend = blend });
    };
    const auto effect = [&](const char* fragment, VkFormat format) {
        return createPipeline(
            context,
            { .vertexShader = "fullscreen.vert", .fragmentShader = fragment, .layout = effectLayout.get(), .colorFormat = format });
    };
    downPipeline = fullscreen("bloom_down.frag", kHdrFormat, Blend::None);
    upPipeline = fullscreen("bloom_up.frag", kHdrFormat, Blend::Additive);
    compositePipeline = fullscreen("composite.frag", context.colorFormat(), Blend::None);
    occlusionPipeline = effect("ssao.frag", kOcclusionFormat);
    blurPipeline = effect("ssao_blur.frag", kOcclusionFormat);
    cloudPipeline = effect("clouds.frag", kHdrFormat);
    airPipeline = effect("haze.frag", kHdrFormat);
    lightingPipeline = effect("lighting.frag", kHdrFormat);
    temporalPipeline = effect("taa.frag", kHdrFormat);
}

void PostProcess::resize()
{
    createTargets();
    writeDescriptors();
}

bool PostProcess::setRenderScale(float scale)
{
    const VkExtent2D wanted = scaled(context.extent(), scale);
    renderScale_ = scale;
    if (wanted.width == sceneSize.width && wanted.height == sceneSize.height)
        return false;
    resize();
    return true;
}

void PostProcess::createTargets()
{
    windowSize = context.extent();
    sceneSize = scaled(windowSize, renderScale_);
    halfSize = { std::max(1u, (sceneSize.width + 1) / 2), std::max(1u, (sceneSize.height + 1) / 2) };
    sampleCount = chooseSampleCount(context, settings.msaaSamples);

    constexpr VkImageUsageFlags kTarget = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    constexpr VkImageUsageFlags kDepthTarget = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    const auto make = [&](Image& image, bool wanted, const char* name, const VkImageCreateInfo& info, VkImageAspectFlags aspect) {
        image = Image();
        if (!wanted)
            return;
        image = Image(context.deviceRef(), info, aspect);
        context.name(image.handle(), name);
    };
    const auto makeColor = [&](Image& image, bool wanted, const char* name, VkExtent2D extent, VkFormat format, VkImageUsageFlags usage,
                               VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT) {
        make(image, wanted, name, imageInfo(extent, format, usage, samples), VK_IMAGE_ASPECT_COLOR_BIT);
    };
    const auto makeDepth = [&](Image& image, bool wanted, const char* name, VkImageUsageFlags usage, VkSampleCountFlagBits samples) {
        make(image, wanted, name, imageInfo(sceneSize, kDepthFormat, usage, samples), VK_IMAGE_ASPECT_DEPTH_BIT);
    };
    makeColor(msaaColor, multisampled(), "scene colour (multisampled)", sceneSize, kHdrFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
              sampleCount);
    makeColor(msaaData, multisampled(), "scene data (multisampled)", sceneSize, kDataFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
              sampleCount);
    makeDepth(msaaDepth, multisampled(), "scene depth (multisampled)", kDepthTarget, sampleCount);
    makeColor(solid, true, "solid scene colour", sceneSize, kHdrFormat, kTarget | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    makeColor(data, true, "solid scene data", sceneSize, kDataFormat, kTarget);
    makeDepth(solidDepth, true, "solid scene depth", kDepthTarget | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
              VK_SAMPLE_COUNT_1_BIT);
    makeDepth(frontDepth, true, "front depth", kDepthTarget | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
              VK_SAMPLE_COUNT_1_BIT);
    makeColor(lit, true, "lit scene", sceneSize, kHdrFormat, kTarget | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    makeColor(clouds, true, "clouds", halfSize, kHdrFormat, kTarget);
    makeColor(air, true, "haze", halfSize, kHdrFormat, kTarget);
    for (Image& image : occlusion)
        makeColor(image, true, "ambient occlusion", halfSize, kOcclusionFormat, kTarget);
    for (Image& image : history)
        makeColor(image, temporalEnabled(), "temporal history", sceneSize, kHdrFormat, kTarget);
    historyLayoutReady = false;
    historyValid = false;
    historyIndex = 0;
    finalSource = Lit;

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
            makeColor(level.image, true, "bloom level", extent, kHdrFormat, kTarget);
            bloomLevels.push_back(std::move(level));
        }
    }
}

VkImageView PostProcess::sourceView(Source source) const
{
    return source == Lit ? lit.view() : history[source == HistoryA ? 0 : 1].view();
}

void PostProcess::writeDescriptors()
{
    vkCheck(vkResetDescriptorPool(context.device(), descriptorPool.get(), 0), "vkResetDescriptorPool");
    downSets.clear();
    upSets.clear();
    bloomSourceSets = {};
    compositeSets = {};
    compositePlainSets = {};
    temporalSets = {};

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

    const auto makeTextureSet = [&]<std::size_t kCount>(VkDescriptorSetLayout set,
                                                        const std::array<VkDescriptorImageInfo, kCount>& images) {
        const VkDescriptorSet descriptor = allocateDescriptorSet(context.device(), descriptorPool.get(), set);
        std::array<VkWriteDescriptorSet, kCount> writes{};
        for (std::uint32_t i = 0; i < kCount; ++i)
            writes[i] = { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                          .dstSet = descriptor,
                          .dstBinding = i,
                          .descriptorCount = 1,
                          .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                          .pImageInfo = &images[i] };
        vkUpdateDescriptorSets(context.device(), static_cast<std::uint32_t>(kCount), writes.data(), 0, nullptr);
        return descriptor;
    };
    const auto smooth = [&](const Image& image) {
        return VkDescriptorImageInfo{ sampler.get(), image.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    };
    const auto exact = [&](const Image& depthImage) {
        return VkDescriptorImageInfo{ pointSampler.get(), depthImage.view(), VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
    };
    const auto makeEffectSet = [&](const Image& first, const Image& second, const Image& third, const Image& fourth) {
        return makeTextureSet(effectSetLayout.get(), std::array<VkDescriptorImageInfo, kEffectBindings>{
                                                         smooth(first), smooth(second), exact(solidDepth), smooth(third), smooth(fourth) });
    };

    for (std::size_t i = 0; i < SourceCount; ++i) {
        const Source source = static_cast<Source>(i);
        const bool available = source == Lit || history[0].handle() != VK_NULL_HANDLE;
        if (!available)
            continue;
        const VkImageView view = sourceView(source);
        bloomSourceSets[i] = makeSet(view, view);
        compositePlainSets[i] = makeSet(view, view);
        compositeSets[i] = bloomLevels.empty() ? compositePlainSets[i] : makeSet(view, bloomLevels.front().image.view());
    }
    for (std::size_t i = 1; i < bloomLevels.size(); ++i) {
        const VkImageView source = bloomLevels[i - 1].image.view();
        downSets.push_back(makeSet(source, source));
    }
    for (std::size_t i = 0; i + 1 < bloomLevels.size(); ++i) {
        const VkImageView source = bloomLevels[i + 1].image.view();
        upSets.push_back(makeSet(source, source));
    }

    solidSet = makeEffectSet(solid, data, data, data);
    blurHorizontalSet = makeEffectSet(solid, data, occlusion[0], data);
    blurVerticalSet = makeEffectSet(solid, data, occlusion[1], data);
    lightingSet = makeEffectSet(solid, data, occlusion[0], air);
    if (temporalEnabled()) {
        for (std::size_t read = 0; read < 2; ++read)
            temporalSets[read] = makeTextureSet(
                effectSetLayout.get(), std::array<VkDescriptorImageInfo, kEffectBindings>{
                                           smooth(lit), smooth(history[read]), exact(frontDepth), smooth(data), exact(solidDepth) });
    }
    sceneDescriptor = makeTextureSet(sceneLayout.get(), std::array<VkDescriptorImageInfo, kSceneBindings>{ smooth(solid), exact(solidDepth),
                                                                                                           smooth(air), smooth(clouds) });
}

void PostProcess::beginSolids(VkCommandBuffer cmd, const VkClearColorValue& clearColor)
{
    std::vector<VkImageMemoryBarrier2> barriers{ transition(solid.handle(), kDiscarded, kAsColorTarget),
                                                 transition(data.handle(), kDiscarded, kAsColorTarget),
                                                 transition(solidDepth.handle(), kDiscardedDepth, kResolvedDepth, kWholeDepth) };
    if (multisampled()) {
        barriers.push_back(transition(msaaColor.handle(), kDiscarded, kAsColorTarget));
        barriers.push_back(transition(msaaData.handle(), kDiscarded, kAsColorTarget));
        barriers.push_back(transition(msaaDepth.handle(), kDiscardedDepth, kAsDepthTarget, kWholeDepth));
    }
    context.barrier(cmd, barriers);

    std::array<VkRenderingAttachmentInfo, 2> colors{
        colorAttachment(multisampled() ? msaaColor.view() : solid.view(), VK_ATTACHMENT_LOAD_OP_CLEAR, clearColor),
        colorAttachment(multisampled() ? msaaData.view() : data.view(), VK_ATTACHMENT_LOAD_OP_CLEAR),
    };
    VkRenderingAttachmentInfo depth{ .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                     .imageView = multisampled() ? msaaDepth.view() : solidDepth.view(),
                                     .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                                     .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                                     .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
                                     .clearValue = { .depthStencil = { 1.0f, 0 } } };
    if (multisampled()) {
        colors[1].resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        colors[1].resolveImageView = data.view();
        colors[1].resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colors[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth.resolveMode = depthResolveMode;
        depth.resolveImageView = solidDepth.view();
        depth.resolveImageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    }
    beginPass(cmd, colors, &depth, sceneSize);
}

void PostProcess::endSolids(VkCommandBuffer cmd)
{
    context.endRendering(cmd);
    std::array<VkImageMemoryBarrier2, 4> barriers{
        transition(data.handle(), kAsColorTarget, kAsTexture),
        transition(solidDepth.handle(), kResolvedDepth, kAsReadableDepth, kWholeDepth),
        transition(multisampled() ? msaaColor.handle() : solid.handle(), kAsColorTarget, kAsColorTarget),
        transition(msaaDepth.handle(), kAsDepthTarget, kAsDepthTarget, kWholeDepth),
    };
    context.barrier(cmd, std::span(barriers.data(), multisampled() ? 4 : 3));
}

void PostProcess::recordClouds(VkCommandBuffer cmd, VkDescriptorSet frameSet, const glm::mat4& projection)
{
    context.beginLabel(cmd, "clouds");
    Render::EffectPush push = scenePush(projection);
    drawEffect(cmd, cloudPipeline.get(), frameSet, solidSet, clouds, halfSize, push);
    context.endLabel(cmd);
}

void PostProcess::beginSky(VkCommandBuffer cmd)
{
    VkRenderingAttachmentInfo color = colorAttachment(multisampled() ? msaaColor.view() : solid.view(), VK_ATTACHMENT_LOAD_OP_LOAD);
    VkRenderingAttachmentInfo depth{ .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                     .imageView = multisampled() ? msaaDepth.view() : solidDepth.view(),
                                     .imageLayout = multisampled() ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                                                                   : VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                                     .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
                                     .storeOp = multisampled() ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE };
    if (multisampled()) {
        color.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        color.resolveImageView = solid.view();
        color.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    }
    beginPass(cmd, { &color, 1 }, &depth, sceneSize);
}

void PostProcess::endSky(VkCommandBuffer cmd)
{
    context.endRendering(cmd);
    const VkImageMemoryBarrier2 barrier = transition(solid.handle(), kAsColorTarget, kAsTexture);
    context.barrier(cmd, { &barrier, 1 });
}

void PostProcess::beginPass(VkCommandBuffer cmd,
                            std::span<const VkRenderingAttachmentInfo> colors,
                            const VkRenderingAttachmentInfo* depth,
                            VkExtent2D extent)
{
    const VkRenderingInfo rendering{ .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                                     .renderArea = { { 0, 0 }, extent },
                                     .layerCount = 1,
                                     .colorAttachmentCount = static_cast<std::uint32_t>(colors.size()),
                                     .pColorAttachments = colors.data(),
                                     .pDepthAttachment = depth };
    context.beginRendering(cmd, rendering);
    setViewport(cmd, extent);
}

Render::EffectPush PostProcess::scenePush(const glm::mat4& projection) const
{
    Render::EffectPush push;
    push.projection = { projection[0][0], projection[1][1], projection[2][0], projection[2][1] };
    push.depthTerms = { projection[2][2], projection[3][2], kOcclusionRadius, settings.ambientOcclusion };
    push.texelSize = { 1.0f / float(sceneSize.width), 1.0f / float(sceneSize.height) };
    return push;
}

void PostProcess::drawEffect(VkCommandBuffer cmd,
                             VkPipeline pipeline,
                             VkDescriptorSet frameSet,
                             VkDescriptorSet set,
                             const Image& target,
                             VkExtent2D extent,
                             const Render::EffectPush& push)
{
    const VkImageMemoryBarrier2 toTarget = transition(target.handle(), kDiscarded, kAsColorTarget);
    context.barrier(cmd, { &toTarget, 1 });
    const VkRenderingAttachmentInfo attachment = colorAttachment(target.view(), VK_ATTACHMENT_LOAD_OP_DONT_CARE);
    beginPass(cmd, { &attachment, 1 }, nullptr, extent);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    const std::array<VkDescriptorSet, 2> sets{ frameSet, set };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, effectLayout.get(), 0, static_cast<std::uint32_t>(sets.size()),
                            sets.data(), 0, nullptr);
    vkCmdPushConstants(cmd, effectLayout.get(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    context.endRendering(cmd);
    const VkImageMemoryBarrier2 toTexture = transition(target.handle(), kAsColorTarget, kAsTexture);
    context.barrier(cmd, { &toTexture, 1 });
}

void PostProcess::recordLighting(VkCommandBuffer cmd, VkDescriptorSet frameSet, const EffectParams& params)
{
    context.beginLabel(cmd, "lighting");
    Render::EffectPush push = scenePush(params.projection);
    push.reflection = { reflectionsEnabled() ? 1.0f : 0.0f, kReflectionDistance,
                        temporalEnabled() ? float(params.frameIndex & 1023u) : 0.0f, params.timeSeconds };
    if (params.plain)
        push.flags |= Render::kEffectPlain;

    if (occlusionEnabled()) {
        drawEffect(cmd, occlusionPipeline.get(), frameSet, solidSet, occlusion[0], halfSize, push);
        drawEffect(cmd, blurPipeline.get(), frameSet, blurHorizontalSet, occlusion[1], halfSize, push);
        push.flags |= Render::kEffectBlurVertical;
        drawEffect(cmd, blurPipeline.get(), frameSet, blurVerticalSet, occlusion[0], halfSize, push);
        push.flags &= ~Render::kEffectBlurVertical;
    } else {
        const VkImageMemoryBarrier2 unused = transition(occlusion[0].handle(), kDiscarded, kAsTexture);
        context.barrier(cmd, { &unused, 1 });
    }
    drawEffect(cmd, airPipeline.get(), frameSet, solidSet, air, halfSize, push);
    drawEffect(cmd, lightingPipeline.get(), frameSet, lightingSet, lit, sceneSize, push);
    context.endLabel(cmd);
}

void PostProcess::beginTranslucents(VkCommandBuffer cmd, bool keepBackground)
{
    std::vector<VkImageMemoryBarrier2> before{ transition(solidDepth.handle(), kAsReadableDepth, kAsCopySource, kWholeDepth),
                                               transition(frontDepth.handle(), kDiscardedDepth, kAsCopyTarget, kWholeDepth) };
    if (keepBackground) {
        before.push_back(transition(lit.handle(), kAsTexture, kAsCopySource));
        before.push_back(transition(solid.handle(), kAsTexture, kAsCopyTarget));
    }
    context.barrier(cmd, before);

    VkImageCopy region{ .srcSubresource = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1 },
                        .dstSubresource = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1 },
                        .extent = { sceneSize.width, sceneSize.height, 1 } };
    vkCmdCopyImage(cmd, solidDepth.handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, frontDepth.handle(),
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    if (keepBackground) {
        region.srcSubresource.aspectMask = region.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        vkCmdCopyImage(cmd, lit.handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, solid.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                       &region);
    }

    std::vector<VkImageMemoryBarrier2> after{ transition(solidDepth.handle(), kAsCopySource, kAsReadableDepth, kWholeDepth),
                                              transition(frontDepth.handle(), kAsCopyTarget, kAsDepthTarget, kWholeDepth),
                                              transition(lit.handle(), keepBackground ? kAsCopySource : kAsTexture, kAsColorTarget) };
    if (keepBackground)
        after.push_back(transition(solid.handle(), kAsCopyTarget, kAsTexture));
    context.barrier(cmd, after);

    const VkRenderingAttachmentInfo color = colorAttachment(lit.view(), VK_ATTACHMENT_LOAD_OP_LOAD);
    const VkRenderingAttachmentInfo depth{ .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                           .imageView = frontDepth.view(),
                                           .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                                           .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
                                           .storeOp = VK_ATTACHMENT_STORE_OP_STORE };
    beginPass(cmd, { &color, 1 }, &depth, sceneSize);
}

void PostProcess::endTranslucents(VkCommandBuffer cmd)
{
    context.endRendering(cmd);
    const std::array<VkImageMemoryBarrier2, 2> barriers{ transition(lit.handle(), kAsColorTarget, kAsTexture),
                                                         transition(frontDepth.handle(), kAsDepthTarget, kAsReadableDepth, kWholeDepth) };
    context.barrier(cmd, barriers);
}

void PostProcess::recordTemporal(VkCommandBuffer cmd, VkDescriptorSet frameSet, const EffectParams& params)
{
    finalSource = Lit;
    if (!temporalEnabled() || params.plain) {
        historyValid = false;
        return;
    }
    context.beginLabel(cmd, "temporal");
    if (!historyLayoutReady) {
        const std::array<VkImageMemoryBarrier2, 2> init{ transition(history[0].handle(), kDiscarded, kAsTexture),
                                                         transition(history[1].handle(), kDiscarded, kAsTexture) };
        context.barrier(cmd, init);
        historyLayoutReady = true;
    }
    Render::EffectPush push = scenePush(params.steadyProjection);
    push.reproject = params.reproject;
    push.historyWeight = params.precipitation > 0.05f ? kHistoryWeightPrecipitation : kHistoryWeight;
    push.flags = historyValid ? Render::kEffectHistoryValid : 0u;
    const std::uint32_t write = 1 - historyIndex;
    drawEffect(cmd, temporalPipeline.get(), frameSet, temporalSets[historyIndex], history[write], sceneSize, push);
    historyIndex = write;
    historyValid = true;
    finalSource = write == 0 ? HistoryA : HistoryB;
    context.endLabel(cmd);
}

void PostProcess::recordBloom(VkCommandBuffer cmd)
{
    if (bloomLevels.empty())
        return;
    context.beginLabel(cmd, "bloom");

    std::vector<VkImageMemoryBarrier2>& toTargets = bloomBarriers;
    toTargets.clear();
    for (const BloomLevel& level : bloomLevels)
        toTargets.push_back(transition(level.image.handle(), kDiscarded, kAsColorTarget));
    context.barrier(cmd, toTargets);

    const auto draw = [&](std::size_t target, VkPipeline pipeline, VkDescriptorSet set, VkExtent2D sourceExtent, bool load,
                          bool prefilter) {
        const BloomLevel& level = bloomLevels[target];
        const VkRenderingAttachmentInfo attachment =
            colorAttachment(level.image.view(), load ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE);
        beginPass(cmd, { &attachment, 1 }, nullptr, level.extent);
        const Render::PostPush push{ .texelSize = { 1.0f / float(sourceExtent.width), 1.0f / float(sourceExtent.height) },
                                     .threshold = kBloomThreshold,
                                     .knee = kBloomKnee,
                                     .prefilter = prefilter ? 1u : 0u };
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout.get(), 0, 1, &set, 0, nullptr);
        vkCmdPushConstants(cmd, layout.get(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        context.endRendering(cmd);
        const VkImageMemoryBarrier2 toTexture = transition(level.image.handle(), kAsColorTarget, kAsTexture);
        context.barrier(cmd, { &toTexture, 1 });
    };

    for (std::size_t i = 0; i < bloomLevels.size(); ++i)
        draw(i, downPipeline.get(), i == 0 ? bloomSourceSets[finalSource] : downSets[i - 1], i == 0 ? sceneSize : bloomLevels[i - 1].extent,
             false, i == 0);

    for (std::size_t i = bloomLevels.size() - 1; i-- > 0;) {
        const VkImageMemoryBarrier2 barrier = transition(bloomLevels[i].image.handle(), kAsTexture, kAsColorTarget);
        context.barrier(cmd, { &barrier, 1 });
        draw(i, upPipeline.get(), upSets[i], bloomLevels[i + 1].extent, true, false);
    }
    context.endLabel(cmd);
}

void PostProcess::beginComposite(VkCommandBuffer cmd, const Frame& frame, const CompositeParams& params)
{
    const VkImageMemoryBarrier2 toTarget = transition(frame.colorImage, { kColorStage }, kAsColorTarget);
    context.barrier(cmd, { &toTarget, 1 });
    const VkRenderingAttachmentInfo attachment = colorAttachment(frame.colorView, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
    beginPass(cmd, { &attachment, 1 }, nullptr, context.extent());

    context.beginLabel(cmd, "composite");
    const bool bloom = bloomEnabled() && params.debugView == 0;
    const VkDescriptorSet set = bloom ? compositeSets[finalSource] : compositePlainSets[finalSource];
    const Render::PostPush push{ .texelSize = { 1.0f / float(sceneSize.width), 1.0f / float(sceneSize.height) },
                                 .bloomStrength = bloom ? settings.bloomStrength : 0.0f,
                                 .debugView = params.debugView,
                                 .manualSrgb = params.manualSrgb ? 1u : 0u };
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compositePipeline.get());
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout.get(), 0, 1, &set, 0, nullptr);
    vkCmdPushConstants(cmd, layout.get(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    context.endLabel(cmd);
}

void PostProcess::endComposite(VkCommandBuffer cmd, const Frame& frame)
{
    context.endRendering(cmd);

    const VkImageMemoryBarrier2 toPresent =
        transition(frame.colorImage, kAsColorTarget, { kColorStage, 0, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR });
    context.barrier(cmd, { &toPresent, 1 });
}
}
