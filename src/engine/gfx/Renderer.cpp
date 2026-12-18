#include "Renderer.hpp"

#include "VulkanCheck.hpp"
#include "engine/core/Log.hpp"
#include "engine/render/Atmosphere.hpp"
#include "engine/render/DiagnosticsOverlay.hpp"
#include "engine/render/Hud.hpp"
#include "engine/render/ShaderInterface.hpp"

#include <algorithm>
#include <cmath>

namespace Engine::Gfx {

namespace {
// The overlay needs roughly 90k vertices.
constexpr std::size_t kOverlayVertexCapacity = 128 * 1024;
constexpr float kWorldStatsInterval = 0.25f;
// Distance fog, in blocks. Underwater the shaders use their own, shorter range.
constexpr float kFogStart = 58.0f;
constexpr float kFogEnd = 190.0f;
constexpr VkClearColorValue kClearColor{ { 0.05f, 0.06f, 0.08f, 1.0f } };
}  // namespace

Renderer::Renderer(VulkanContext& context, Voxel::ChunkManager& world)
    : context(context), world(world), uploader(context), chunks(context, uploader, world), atlas(context, uploader), shadowMap(context)
{
    createFrameResources();
    layouts = createPipelineLayouts(context.device(), frameSetLayout.get(), atlas.setLayout());
    pipelines = createPipelines(context.device(), layouts, context.colorFormat(), context.sampleCount());
    pipelineColorFormat = context.colorFormat();
    pipelineSamples = context.sampleCount();
    chunks.uploadAll();
    logInfo("Renderer ready on {}", context.deviceName());
}

Renderer::~Renderer()
{
    // Nothing below may be destroyed while the GPU is still using it.
    context.waitIdle();
}

void Renderer::createFrameResources()
{
    const VkDevice device = context.device();

    const std::array<VkDescriptorSetLayoutBinding, 2> bindings{ {
        { .binding = 0,
          .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
          .descriptorCount = 1,
          .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT },
        { .binding = 1,
          .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
          .descriptorCount = 1,
          .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT },
    } };
    frameSetLayout = createDescriptorSetLayout(device, bindings);

    const std::array<VkDescriptorPoolSize, 2> sizes{ {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kFramesInFlight },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kFramesInFlight },
    } };
    descriptorPool = createDescriptorPool(device, kFramesInFlight, sizes);

    constexpr VkMemoryPropertyFlags kHostMemory = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (FrameResources& frame : frames) {
        frame.uniforms = Buffer(context.deviceRef(), sizeof(Render::FrameUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, kHostMemory);
        frame.overlayVertices = Buffer(context.deviceRef(), sizeof(Render::OverlayVertex) * kOverlayVertexCapacity,
                                       VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, kHostMemory);
        frame.set = allocateDescriptorSet(device, descriptorPool.get(), frameSetLayout.get());

        const VkDescriptorBufferInfo uniforms{ frame.uniforms.handle(), 0, sizeof(Render::FrameUniforms) };
        const VkDescriptorImageInfo shadows{ shadowMap.sampler(), shadowMap.view(), VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
        const std::array<VkWriteDescriptorSet, 2> writes{ {
            { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
              .dstSet = frame.set,
              .dstBinding = 0,
              .descriptorCount = 1,
              .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
              .pBufferInfo = &uniforms },
            { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
              .dstSet = frame.set,
              .dstBinding = 1,
              .descriptorCount = 1,
              .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
              .pImageInfo = &shadows },
        } };
        vkUpdateDescriptorSets(device, writes.size(), writes.data(), 0, nullptr);
    }
}

void Renderer::drawFrame(const Render::RenderScene& scene)
{
    // Pipelines only depend on the swapchain format, which rarely changes.
    if (context.colorFormat() != pipelineColorFormat || context.sampleCount() != pipelineSamples) {
        context.waitIdle();
        pipelines = createPipelines(context.device(), layouts, context.colorFormat(), context.sampleCount());
        pipelineColorFormat = context.colorFormat();
        pipelineSamples = context.sampleCount();
    }

    const std::optional<Frame> frame = context.beginFrame();
    if (!frame)
        return;
    const FrameResources& resources = frames[frame->slot];

    const Render::CameraView& camera = scene.camera;
    chunks.update(scene.originChunk);
    chunks.prepareFrame(scene.originChunk, Render::Frustum(camera.proj * camera.view));
    atlas.stream(chunks.nearestDistance(camera.position), scene.timeSeconds);

    const Render::ShadowCascades cascades = Render::fitShadowCascades(camera, scene.sun.direction, chunks.bounds(), ShadowMap::kResolution);
    writeUniforms(resources, scene, cascades);
    const std::uint32_t overlayVertexCount = writeOverlay(resources, scene);

    recordShadows(*frame, cascades);
    recordMainPass(*frame, scene, overlayVertexCount);
    context.endFrame();
}

void Renderer::writeUniforms(const FrameResources& resources,
                             const Render::RenderScene& scene,
                             const Render::ShadowCascades& cascades) const
{
    Render::FrameUniforms uniforms;
    uniforms.view = scene.camera.view;
    uniforms.proj = scene.camera.proj;
    std::copy(cascades.viewProj.begin(), cascades.viewProj.end(), uniforms.cascadeViewProj);
    uniforms.cameraPosition = glm::vec4(scene.camera.position, 1.0f);
    uniforms.sunDirection = glm::vec4(scene.sun.direction, scene.sun.intensity);
    uniforms.sunColor = glm::vec4(scene.sun.color, scene.exposure);
    uniforms.cascadeSplits = cascades.splits;
    uniforms.cameraNear = std::max(scene.camera.nearPlane, 0.01f);
    uniforms.cascadeBlendFraction = Render::kCascadeBlendFraction;
    uniforms.shadowDepthRange = cascades.depthRange;
    uniforms.debugView = static_cast<std::uint32_t>(scene.debugView);
    uniforms.manualSrgb = context.colorFormatIsSrgb() ? 0u : 1u;
    const Render::Atmosphere& sky = scene.atmosphere;
    uniforms.skyZenith = glm::vec4(sky.zenith, sky.starVisibility);
    uniforms.skyHorizon = glm::vec4(sky.horizon, sky.twilight);
    uniforms.fogColor = glm::vec4(sky.fog, sky.underwater);
    uniforms.fogRange = glm::vec4(kFogStart, kFogEnd, sky.dayAmount, scene.timeSeconds);
    uniforms.ambientSky = glm::vec4(sky.ambientSky, 0.0f);
    uniforms.ambientGround = glm::vec4(sky.ambientGround, 0.0f);
    uniforms.worldOrigin =
        glm::vec4(float(scene.originChunk.x * Voxel::ChunkSize), 0.0f, float(scene.originChunk.z * Voxel::ChunkSize), 0.0f);
    resources.uniforms.write(&uniforms, sizeof(uniforms));
}

std::uint32_t Renderer::writeOverlay(const FrameResources& resources, const Render::RenderScene& scene)
{
    Render::OverlayCanvas canvas;
    if (scene.overlay) {
        if (worldStatsTime < 0.0f || scene.timeSeconds - worldStatsTime >= kWorldStatsInterval) {
            worldStats = world.debugStats();
            worldStatsTime = scene.timeSeconds;
        }
        Render::drawDiagnosticsOverlay(canvas, {
                                                   .request = *scene.overlay,
                                                   .geometry = chunks.stats(),
                                                   .world = worldStats,
                                                   .width = context.extent().width,
                                                   .height = context.extent().height,
                                                   .fovRadians = scene.camera.fovRadians,
                                                   .debugView = scene.debugView,
                                                   .gpuName = context.deviceName(),
                                                   .residentMip = atlas.residentMip(),
                                               });
    }
    Render::drawHud(canvas, scene.hud, context.extent().width, context.extent().height);

    std::size_t count = canvas.vertices().size();
    if (count > kOverlayVertexCapacity) {
        count = kOverlayVertexCapacity - kOverlayVertexCapacity % 3;  // Whole triangles.
        if (!overlayOverflowLogged)
            logInfo("The overlay is larger than its vertex buffer and was clipped");
        overlayOverflowLogged = true;
    }
    resources.overlayVertices.write(canvas.vertices().data(), count * sizeof(Render::OverlayVertex));
    return static_cast<std::uint32_t>(count);
}

void Renderer::recordShadows(const Frame& frame, const Render::ShadowCascades& cascades)
{
    const VkCommandBuffer cmd = frame.cmd;
    const VkPipelineLayout layout = layouts.voxel.get();
    context.beginLabel(cmd, "shadow cascades");

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.shadow.get());
    // Set 1 only: the caster shaders must not see the map they are rendering.
    const VkDescriptorSet atlasSet = atlas.set();
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 1, 1, &atlasSet, 0, nullptr);

    shadowMap.render(cmd, [&](std::uint32_t cascade) {
        vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, offsetof(Render::VoxelPush, shadowViewProj), sizeof(glm::mat4),
                           &cascades.viewProj[cascade]);
        chunks.drawAll(cmd, layout);
    });
    context.endLabel(cmd);
}

void Renderer::recordMainPass(const Frame& frame, const Render::RenderScene& scene, std::uint32_t overlayVertexCount)
{
    const VkCommandBuffer cmd = frame.cmd;
    const VkExtent2D extent = context.extent();
    const Image& depth = context.depthBuffer();
    const bool multisampled = context.sampleCount() != VK_SAMPLE_COUNT_1_BIT;

    // Both attachments are cleared, so their old contents are discarded. The
    // colour stage chains with the acquire semaphore; the depth stages wait for
    // the previous frame, which shares the depth buffer.
    constexpr VkPipelineStageFlags2 kDepthStages =
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    VkImageMemoryBarrier2 color{ .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
                                 .srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                 .dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                 .dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                                 .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                                 .newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                 .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                 .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                 .image = frame.colorImage,
                                 .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 } };
    const VkImageMemoryBarrier2 depthBarrier{ .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
                                              .srcStageMask = kDepthStages,
                                              .srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                                              .dstStageMask = kDepthStages,
                                              .dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                                                               VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                                              .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                                              .newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                                              .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                              .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                              .image = depth.handle(),
                                              .subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 } };
    // The multisampled target is shared by the frames in flight, like the depth buffer.
    VkImageMemoryBarrier2 multisampledBarrier = color;
    multisampledBarrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    multisampledBarrier.image = context.multisampledColor().handle();
    std::array<VkImageMemoryBarrier2, 3> toAttachments{ color, depthBarrier, multisampledBarrier };
    context.barrier(cmd, std::span(toAttachments).first(multisampled ? 3 : 2));

    // With multisampling the scene is drawn into the shared target and averaged
    // into the swapchain image at the end of the pass; the samples are then not needed.
    VkRenderingAttachmentInfo colorAttachment{ .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                               .imageView = frame.colorView,
                                               .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                               .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                                               .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
                                               .clearValue = { .color = kClearColor } };
    if (multisampled) {
        colorAttachment.imageView = context.multisampledColor().view();
        colorAttachment.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        colorAttachment.resolveImageView = frame.colorView;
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
                                     .renderArea = { { 0, 0 }, extent },
                                     .layerCount = 1,
                                     .colorAttachmentCount = 1,
                                     .pColorAttachments = &colorAttachment,
                                     .pDepthAttachment = &depthAttachment };
    context.beginRendering(cmd, rendering);

    const VkViewport viewport{ 0.0f, 0.0f, float(extent.width), float(extent.height), 0.0f, 1.0f };
    const VkRect2D scissor{ { 0, 0 }, extent };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    context.beginLabel(cmd, "sky");
    const Render::CameraView& camera = scene.camera;
    const Render::SkyPush sky{ .forward = camera.forward,
                               .tanHalfFov = std::tan(camera.fovRadians * 0.5f),
                               .right = camera.right,
                               .aspect = camera.aspect,
                               .up = camera.up,
                               .time = scene.timeSeconds,
                               .sunDirection = scene.atmosphere.sunDirection,
                               .manualSrgb = context.colorFormatIsSrgb() ? 0.0f : 1.0f,
                               .moonDirection = scene.atmosphere.moonDirection,
                               .starVisibility = scene.atmosphere.starVisibility,
                               .zenith = scene.atmosphere.zenith,
                               .twilight = scene.atmosphere.twilight,
                               .horizon = scene.atmosphere.horizon,
                               .dayAmount = scene.atmosphere.dayAmount,
                               .underwaterColor = Render::underwaterFogColor(scene.atmosphere.dayAmount),
                               .underwater = scene.atmosphere.underwater };
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.sky.get());
    vkCmdPushConstants(cmd, layouts.sky.get(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(sky), &sky);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    context.endLabel(cmd);

    context.beginLabel(cmd, "voxels");
    const std::array<VkDescriptorSet, 2> sets{ frames[frame.slot].set, atlas.set() };
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.voxel.get());
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layouts.voxel.get(), 0, sets.size(), sets.data(), 0, nullptr);
    chunks.drawVisible(cmd, layouts.voxel.get());
    context.endLabel(cmd);

    // Water last: it blends with everything that is already drawn.
    context.beginLabel(cmd, "water");
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.water.get());
    chunks.drawVisibleWater(cmd, layouts.voxel.get());
    context.endLabel(cmd);

    if (scene.targetBlock) {
        context.beginLabel(cmd, "block outline");
        const Voxel::Int3 block = *scene.targetBlock;
        const Voxel::Int3 origin = scene.originChunk;
        const Render::OutlinePush outline{ .viewProj = camera.proj * camera.view,
                                           .block = { float(block.x - origin.x * Voxel::ChunkSize), float(block.y),
                                                      float(block.z - origin.z * Voxel::ChunkSize), 0.0f } };
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.outline.get());
        vkCmdPushConstants(cmd, layouts.outline.get(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(outline), &outline);
        vkCmdDraw(cmd, Render::kOutlineVertexCount, 1, 0, 0);
        context.endLabel(cmd);
    }

    if (overlayVertexCount > 0) {
        context.beginLabel(cmd, "overlay");
        const Render::OverlayPush push{ .viewportSize = { float(extent.width), float(extent.height) } };
        const VkBuffer vertices = frames[frame.slot].overlayVertices.handle();
        const VkDeviceSize offset = 0;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.overlay.get());
        vkCmdPushConstants(cmd, layouts.overlay.get(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
        vkCmdBindVertexBuffers(cmd, 0, 1, &vertices, &offset);
        vkCmdDraw(cmd, overlayVertexCount, 1, 0, 0);
        context.endLabel(cmd);
    }

    context.endRendering(cmd);

    color.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    color.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    // Presentation waits on the submit semaphore; naming a stage here makes the
    // layout transition happen before that semaphore signals.
    color.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    color.dstAccessMask = 0;
    color.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    context.barrier(cmd, { &color, 1 });
}

}  // namespace Engine::Gfx
