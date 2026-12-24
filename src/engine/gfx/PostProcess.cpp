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
constexpr float kOcclusionRadius = 1.4f;
constexpr float kReflectionDistance = 96.0f;
constexpr float kHistoryWeight = 0.92f;
constexpr float kHistoryWeightPrecipitation = 0.80f;
constexpr std::uint32_t kEffectBindings = 4;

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

VkImageCreateInfo colorImageInfo(VkExtent2D extent,
                                 VkSampleCountFlagBits samples,
                                 VkImageUsageFlags usage,
                                 VkFormat format = PostProcess::kHdrFormat)
{
    return { .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
             .imageType = VK_IMAGE_TYPE_2D,
             .format = format,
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
}

PostProcess::PostProcess(VulkanContext& context, const GraphicsSettings& settings)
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

    const VkDescriptorSetLayout setLayoutHandle = setLayout.get();
    const VkPushConstantRange push{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Render::PostPush) };
    layout = createLayout(device, std::span(&setLayoutHandle, 1), push);

    const VkDescriptorSetLayout effectLayoutHandle = effectSetLayout.get();
    const VkPushConstantRange effectPush{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Render::EffectPush) };
    effectLayout = createLayout(device, std::span(&effectLayoutHandle, 1), effectPush);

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
    occlusionSize = { std::max(1u, (sceneSize.width + 1) / 2), std::max(1u, (sceneSize.height + 1) / 2) };
    sampleCount = chooseSampleCount(context, settings.msaaSamples);
    const bool multisampled = sampleCount != VK_SAMPLE_COUNT_1_BIT;

    const auto depthInfo = [&](VkSampleCountFlagBits samples, VkImageUsageFlags usage) {
        return VkImageCreateInfo{ .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                  .imageType = VK_IMAGE_TYPE_2D,
                                  .format = kDepthFormat,
                                  .extent = { sceneSize.width, sceneSize.height, 1 },
                                  .mipLevels = 1,
                                  .arrayLayers = 1,
                                  .samples = samples,
                                  .tiling = VK_IMAGE_TILING_OPTIMAL,
                                  .usage = usage };
    };
    depth = Image(context.deviceRef(),
                  depthInfo(sampleCount, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | (multisampled ? 0 : VK_IMAGE_USAGE_SAMPLED_BIT)),
                  VK_IMAGE_ASPECT_DEPTH_BIT);
    context.name(depth.handle(), "scene depth");

    depthResolved = Image();
    msaaColor = Image();
    msaaData = Image();
    if (multisampled) {
        depthResolved = Image(context.deviceRef(),
                              depthInfo(VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
                              VK_IMAGE_ASPECT_DEPTH_BIT);
        context.name(depthResolved.handle(), "scene depth (resolved)");
        msaaColor = Image(context.deviceRef(), colorImageInfo(sceneSize, sampleCount, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT),
                          VK_IMAGE_ASPECT_COLOR_BIT);
        context.name(msaaColor.handle(), "scene colour (multisampled)");
        msaaData = Image(context.deviceRef(), colorImageInfo(sceneSize, sampleCount, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, kDataFormat),
                         VK_IMAGE_ASPECT_COLOR_BIT);
        context.name(msaaData.handle(), "scene data (multisampled)");
    }
    constexpr VkImageUsageFlags kTarget = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    resolved = Image(context.deviceRef(), colorImageInfo(sceneSize, VK_SAMPLE_COUNT_1_BIT, kTarget), VK_IMAGE_ASPECT_COLOR_BIT);
    context.name(resolved.handle(), "scene colour (resolved)");
    data = Image(context.deviceRef(), colorImageInfo(sceneSize, VK_SAMPLE_COUNT_1_BIT, kTarget, kDataFormat), VK_IMAGE_ASPECT_COLOR_BIT);
    context.name(data.handle(), "scene data (resolved)");

    lit = Image();
    if (occlusionEnabled() || reflectionsEnabled()) {
        lit = Image(context.deviceRef(), colorImageInfo(sceneSize, VK_SAMPLE_COUNT_1_BIT, kTarget), VK_IMAGE_ASPECT_COLOR_BIT);
        context.name(lit.handle(), "scene colour (lit)");
    }
    for (Image& image : occlusion)
        image = Image();
    if (occlusionEnabled()) {
        for (Image& image : occlusion) {
            image = Image(context.deviceRef(), colorImageInfo(occlusionSize, VK_SAMPLE_COUNT_1_BIT, kTarget, kOcclusionFormat),
                          VK_IMAGE_ASPECT_COLOR_BIT);
            context.name(image.handle(), "ambient occlusion");
        }
    }
    for (Image& image : history)
        image = Image();
    if (temporalEnabled()) {
        for (Image& image : history) {
            image = Image(context.deviceRef(), colorImageInfo(sceneSize, VK_SAMPLE_COUNT_1_BIT, kTarget), VK_IMAGE_ASPECT_COLOR_BIT);
            context.name(image.handle(), "temporal history");
        }
    }
    historyLayoutReady = false;
    historyValid = false;
    historyIndex = 0;
    finalSource = Resolved;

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
            level.image = Image(context.deviceRef(), colorImageInfo(extent, VK_SAMPLE_COUNT_1_BIT, kTarget), VK_IMAGE_ASPECT_COLOR_BIT);
            context.name(level.image.handle(), "bloom level");
            bloomLevels.push_back(std::move(level));
        }
    }
}

VkImageView PostProcess::sourceView(Source source) const
{
    switch (source) {
        case Lit:
            return lit.view();
        case HistoryA:
            return history[0].view();
        case HistoryB:
            return history[1].view();
        default:
            return resolved.view();
    }
}

void PostProcess::writeDescriptors()
{
    vkCheck(vkResetDescriptorPool(context.device(), descriptorPool.get(), 0), "vkResetDescriptorPool");
    downSets.clear();
    upSets.clear();
    bloomSourceSets = {};
    compositeSets = {};
    compositePlainSets = {};
    occlusionSet = blurHorizontalSet = blurVerticalSet = VK_NULL_HANDLE;
    lightingSets = {};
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

    const VkImageView depthView = sampleCount == VK_SAMPLE_COUNT_1_BIT ? depth.view() : depthResolved.view();
    const auto makeEffectSet = [&](VkImageView color, VkImageView second, VkImageView third) {
        const VkDescriptorSet set = allocateDescriptorSet(context.device(), descriptorPool.get(), effectSetLayout.get());
        const std::array<VkDescriptorImageInfo, kEffectBindings> images{ {
            { sampler.get(), color, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { sampler.get(), second, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { pointSampler.get(), depthView, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL },
            { sampler.get(), third, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        } };
        std::array<VkWriteDescriptorSet, kEffectBindings> writes{};
        for (std::uint32_t i = 0; i < kEffectBindings; ++i)
            writes[i] = { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                          .dstSet = set,
                          .dstBinding = i,
                          .descriptorCount = 1,
                          .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                          .pImageInfo = &images[i] };
        vkUpdateDescriptorSets(context.device(), kEffectBindings, writes.data(), 0, nullptr);
        return set;
    };

    const VkImageView scene = resolved.view();
    const VkImageView sceneData = data.view();
    for (std::size_t i = 0; i < SourceCount; ++i) {
        const Source source = static_cast<Source>(i);
        const bool available =
            source == Resolved || (source == Lit && lit.handle()) || ((source == HistoryA || source == HistoryB) && history[0].handle());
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

    occlusionSet = makeEffectSet(scene, sceneData, scene);
    if (occlusion[0].handle()) {
        blurHorizontalSet = makeEffectSet(scene, sceneData, occlusion[0].view());
        blurVerticalSet = makeEffectSet(scene, sceneData, occlusion[1].view());
        lightingSets[0] = makeEffectSet(scene, sceneData, occlusion[0].view());
    }
    lightingSets[1] = makeEffectSet(scene, sceneData, sceneData);
    if (history[0].handle()) {
        for (std::size_t source = 0; source < 2; ++source)
            for (std::size_t read = 0; read < 2; ++read) {
                const VkImageView current = source == 0 ? scene : lit.view();
                if (source == 1 && !lit.handle())
                    continue;
                temporalSets[source][read] = makeEffectSet(current, history[read].view(), sceneData);
            }
    }
}

void PostProcess::beginScene(VkCommandBuffer cmd, const VkClearColorValue& clearColor)
{
    const bool multisampled = sampleCount != VK_SAMPLE_COUNT_1_BIT;

    constexpr VkPipelineStageFlags2 kDepthStages =
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    constexpr VkAccessFlags2 kDepthWrite = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    constexpr VkAccessFlags2 kDepthReadWrite =
        VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    std::vector<VkImageMemoryBarrier2> barriers;
    barriers.push_back(imageBarrier(depth.handle(), VK_IMAGE_ASPECT_DEPTH_BIT, kDepthStages | kFragmentStage, kDepthWrite, kDepthStages,
                                    kDepthReadWrite, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL));
    for (const Image* image : { &resolved, &data })
        barriers.push_back(imageBarrier(image->handle(), VK_IMAGE_ASPECT_COLOR_BIT, kColorStage | kFragmentStage, kColorWrite, kColorStage,
                                        kColorReadWrite, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL));
    if (multisampled) {
        for (const Image* image : { &msaaColor, &msaaData })
            barriers.push_back(imageBarrier(image->handle(), VK_IMAGE_ASPECT_COLOR_BIT, kColorStage, kColorWrite, kColorStage,
                                            kColorReadWrite, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL));
        barriers.push_back(imageBarrier(depthResolved.handle(), VK_IMAGE_ASPECT_DEPTH_BIT, kDepthStages | kFragmentStage, kDepthWrite,
                                        kDepthStages | kColorStage, kDepthReadWrite | kColorWrite, VK_IMAGE_LAYOUT_UNDEFINED,
                                        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL));
    }
    context.barrier(cmd, barriers);

    std::array<VkRenderingAttachmentInfo, 2> colorAttachments{ {
        { .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
          .imageView = resolved.view(),
          .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
          .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
          .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
          .clearValue = { .color = clearColor } },
        { .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
          .imageView = data.view(),
          .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
          .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
          .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
          .clearValue = { .color = { { 0.0f, 0.0f, 0.0f, 0.0f } } } },
    } };
    VkRenderingAttachmentInfo depthAttachment{ .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                               .imageView = depth.view(),
                                               .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                                               .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                                               .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
                                               .clearValue = { .depthStencil = { 1.0f, 0 } } };
    if (multisampled) {
        const std::array<const Image*, 2> targets{ &msaaColor, &msaaData };
        const std::array<const Image*, 2> resolves{ &resolved, &data };
        for (std::size_t i = 0; i < 2; ++i) {
            colorAttachments[i].imageView = targets[i]->view();
            colorAttachments[i].resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
            colorAttachments[i].resolveImageView = resolves[i]->view();
            colorAttachments[i].resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            colorAttachments[i].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        }
        depthAttachment.resolveMode = depthResolveMode;
        depthAttachment.resolveImageView = depthResolved.view();
        depthAttachment.resolveImageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    }
    const VkRenderingInfo rendering{ .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                                     .renderArea = { { 0, 0 }, sceneSize },
                                     .layerCount = 1,
                                     .colorAttachmentCount = static_cast<std::uint32_t>(colorAttachments.size()),
                                     .pColorAttachments = colorAttachments.data(),
                                     .pDepthAttachment = &depthAttachment };
    context.beginRendering(cmd, rendering);
    setViewport(cmd, sceneSize);
}

void PostProcess::endScene(VkCommandBuffer cmd)
{
    context.endRendering(cmd);
    constexpr VkPipelineStageFlags2 kDepthStages =
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    const VkImage sampledDepth = sampleCount == VK_SAMPLE_COUNT_1_BIT ? depth.handle() : depthResolved.handle();
    const std::array<VkImageMemoryBarrier2, 3> barriers{
        imageBarrier(resolved.handle(), VK_IMAGE_ASPECT_COLOR_BIT, kColorStage, kColorWrite, kFragmentStage,
                     VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL),
        imageBarrier(data.handle(), VK_IMAGE_ASPECT_COLOR_BIT, kColorStage, kColorWrite, kFragmentStage,
                     VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL),
        imageBarrier(sampledDepth, VK_IMAGE_ASPECT_DEPTH_BIT, kDepthStages | kColorStage,
                     VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | kColorWrite, kFragmentStage, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                     VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL),
    };
    context.barrier(cmd, barriers);
}

void PostProcess::barrierToSampled(VkCommandBuffer cmd, VkImage image) const
{
    const VkImageMemoryBarrier2 barrier =
        imageBarrier(image, VK_IMAGE_ASPECT_COLOR_BIT, kColorStage, kColorWrite, kFragmentStage, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    context.barrier(cmd, { &barrier, 1 });
}

void PostProcess::barrierToTarget(VkCommandBuffer cmd, VkImage image) const
{
    const VkImageMemoryBarrier2 barrier =
        imageBarrier(image, VK_IMAGE_ASPECT_COLOR_BIT, kColorStage | kFragmentStage, kColorWrite, kColorStage, kColorReadWrite,
                     VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    context.barrier(cmd, { &barrier, 1 });
}

void PostProcess::drawEffect(VkCommandBuffer cmd,
                             VkPipeline pipeline,
                             VkDescriptorSet set,
                             VkImageView target,
                             VkExtent2D extent,
                             const void* push)
{
    const VkRenderingAttachmentInfo attachment{ .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                                .imageView = target,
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
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, effectLayout.get(), 0, 1, &set, 0, nullptr);
    vkCmdPushConstants(cmd, effectLayout.get(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Render::EffectPush), push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    context.endRendering(cmd);
}

void PostProcess::recordEffects(VkCommandBuffer cmd, const EffectParams& params)
{
    finalSource = Resolved;
    if (!effectsEnabled() || params.skip) {
        historyValid = false;
        return;
    }
    context.beginLabel(cmd, "effects");

    const bool occluded = occlusionEnabled();
    const bool reflective = reflectionsEnabled();
    const bool temporal = temporalEnabled();

    Render::EffectPush push;
    push.reproject = params.reproject;
    push.projection = { params.projection[0][0], params.projection[1][1], params.projection[2][0], params.projection[2][1] };
    push.depthTerms = { params.projection[2][2], params.projection[3][2], kOcclusionRadius, settings.ambientOcclusion };
    push.texelSize = { 1.0f / float(sceneSize.width), 1.0f / float(sceneSize.height) };
    push.historyWeight = params.precipitation > 0.05f ? kHistoryWeightPrecipitation : kHistoryWeight;
    push.flags = historyValid ? Render::kEffectHistoryValid : 0u;
    push.reflection = { reflective ? 1.0f : 0.0f, kReflectionDistance, temporal ? float(params.frameIndex & 1023u) : 0.0f,
                        params.timeSeconds };

    if (occluded) {
        barrierToTarget(cmd, occlusion[0].handle());
        drawEffect(cmd, occlusionPipeline.get(), occlusionSet, occlusion[0].view(), occlusionSize, &push);
        barrierToSampled(cmd, occlusion[0].handle());

        barrierToTarget(cmd, occlusion[1].handle());
        push.flags &= ~Render::kEffectBlurVertical;
        drawEffect(cmd, blurPipeline.get(), blurHorizontalSet, occlusion[1].view(), occlusionSize, &push);
        barrierToSampled(cmd, occlusion[1].handle());

        barrierToTarget(cmd, occlusion[0].handle());
        push.flags |= Render::kEffectBlurVertical;
        drawEffect(cmd, blurPipeline.get(), blurVerticalSet, occlusion[0].view(), occlusionSize, &push);
        barrierToSampled(cmd, occlusion[0].handle());
        push.flags &= ~Render::kEffectBlurVertical;
    }

    Source current = Resolved;
    if (occluded || reflective) {
        push.depthTerms.w = occluded ? settings.ambientOcclusion : 0.0f;
        barrierToTarget(cmd, lit.handle());
        drawEffect(cmd, lightingPipeline.get(), lightingSets[occluded ? 0 : 1], lit.view(), sceneSize, &push);
        barrierToSampled(cmd, lit.handle());
        current = Lit;
    }

    if (temporal) {
        if (!historyLayoutReady) {
            const std::array<VkImageMemoryBarrier2, 2> init{
                imageBarrier(history[0].handle(), VK_IMAGE_ASPECT_COLOR_BIT, kColorStage | kFragmentStage, 0, kFragmentStage,
                             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL),
                imageBarrier(history[1].handle(), VK_IMAGE_ASPECT_COLOR_BIT, kColorStage | kFragmentStage, 0, kFragmentStage,
                             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL),
            };
            context.barrier(cmd, init);
            historyLayoutReady = true;
        }
        push.projection = { params.steadyProjection[0][0], params.steadyProjection[1][1], params.steadyProjection[2][0],
                            params.steadyProjection[2][1] };
        push.depthTerms.x = params.steadyProjection[2][2];
        push.depthTerms.y = params.steadyProjection[3][2];
        const std::uint32_t write = 1 - historyIndex;
        barrierToTarget(cmd, history[write].handle());
        drawEffect(cmd, temporalPipeline.get(), temporalSets[current == Lit ? 1 : 0][historyIndex], history[write].view(), sceneSize,
                   &push);
        barrierToSampled(cmd, history[write].handle());
        historyIndex = write;
        historyValid = true;
        current = write == 0 ? HistoryA : HistoryB;
    }
    finalSource = current;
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
        draw(i, downPipeline.get(), i == 0 ? bloomSourceSets[finalSource] : downSets[i - 1], i == 0 ? sceneSize : bloomLevels[i - 1].extent,
             false, i == 0);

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

    const VkImageMemoryBarrier2 toPresent = imageBarrier(frame.colorImage, VK_IMAGE_ASPECT_COLOR_BIT, kColorStage, kColorWrite, kColorStage,
                                                         0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    context.barrier(cmd, { &toPresent, 1 });
}
}
