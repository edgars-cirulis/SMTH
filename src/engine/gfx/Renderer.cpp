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
// Distance fog reaches full strength shortly before the edge of what is drawn, so that neither
// the edge of the loaded chunks nor the end of the distant terrain shows. Underwater the shaders
// use their own, shorter range.
constexpr float kFogEndFraction = 0.94f;
constexpr float kMinFogEnd = 48.0f;
constexpr float kMinFogStart = 40.0f;
// It starts within this share of the loaded distance, and no later than a quarter of its end.
constexpr float kFogStartLoadedFraction = 0.35f;
constexpr float kFogStartEndFraction = 0.25f;
constexpr VkClearColorValue kClearColor{ { 0.05f, 0.06f, 0.08f, 1.0f } };
}  // namespace

Renderer::Renderer(VulkanContext& context, Voxel::ChunkManager& world, const GraphicsSettings& settings)
    : context(context)
    , world(world)
    , settings(settings)
    , uploader(context)
    , chunks(context, uploader, world, settings)
    , farTerrain(context, uploader, chunks.meshArena(), settings)
    , atlas(context, uploader, settings)
    , shadowMap(context, static_cast<std::uint32_t>(settings.shadowResolution))
    , post(context, settings)
    , timer(context)
{
    createFrameResources();
    layouts = createPipelineLayouts(context.device(), frameSetLayout.get(), atlas.setLayout());
    pipelines = createPipelines(context, layouts, pipelineTargets(), settings.textureFilter == TextureFilter::Pixelated);
    pipelineColorFormat = context.colorFormat();
    chunks.uploadAll();
    logInfo("Renderer ready on {}", context.deviceName());
}

PipelineTargets Renderer::pipelineTargets() const
{
    return { .sceneFormat = PostProcess::kHdrFormat, .sceneSamples = post.samples(), .outputFormat = context.colorFormat() };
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
    // The render targets follow the size of the window; the pipelines that write the
    // swapchain follow its format, which rarely changes.
    if (context.extent().width != post.windowExtent().width || context.extent().height != post.windowExtent().height) {
        context.waitIdle();
        post.resize();
    }
    if (context.colorFormat() != pipelineColorFormat) {
        context.waitIdle();
        pipelines = createPipelines(context, layouts, pipelineTargets(), settings.textureFilter == TextureFilter::Pixelated);
        post.rebuildPipelines();
        pipelineColorFormat = context.colorFormat();
    }

    const std::optional<Frame> frame = context.beginFrame();
    if (!frame)
        return;
    const FrameResources& resources = frames[frame->slot];
    timer.collect(frame->slot);

    const Render::CameraView& camera = scene.camera;
    chunks.update(scene.originChunk);
    farTerrain.update(world.overworldConfig(), scene.originChunk);
    chunks.prepareFrame(scene.originChunk, Render::Frustum(camera.proj * camera.view));
    atlas.stream(chunks.nearestDistance(camera.position), scene.timeSeconds);

    const Render::ShadowCascades cascades = Render::fitShadowCascades(camera, scene.sun.direction, chunks.bounds(), shadowMap.resolution());
    chunks.buildDrawLists(frame->slot, cascades.viewProj);
    writeUniforms(resources, scene, cascades);
    const std::uint32_t overlayVertexCount = writeOverlay(resources, scene);

    timer.begin(frame->cmd, frame->slot);
    recordShadows(*frame, cascades);
    timer.mark(frame->cmd, frame->slot, GpuTimer::ShadowsDone);
    recordScene(*frame, scene);
    timer.mark(frame->cmd, frame->slot, GpuTimer::SceneDone);
    // Bloom is skipped while a debug view shows raw values.
    if (scene.debugView == Render::DebugView::Off && post.bloomEnabled())
        post.recordBloom(frame->cmd);
    timer.mark(frame->cmd, frame->slot, GpuTimer::BloomDone);
    recordComposite(*frame, scene, overlayVertexCount);
    timer.mark(frame->cmd, frame->slot, GpuTimer::FrameEnd);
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
    const Render::Atmosphere& sky = scene.atmosphere;
    uniforms.skyZenith = glm::vec4(sky.zenith, sky.starVisibility);
    uniforms.skyHorizon = glm::vec4(sky.horizon, sky.twilight);
    uniforms.fogColor = glm::vec4(sky.fog, sky.underwater);
    const float fogEnd = std::max(kMinFogEnd, kFogEndFraction * farTerrain.visibleBlocks());
    const float fogStart =
        std::max(kMinFogStart, std::min(kFogStartEndFraction * fogEnd, kFogStartLoadedFraction * farTerrain.loadedBlocks()));
    uniforms.fogRange = glm::vec4(fogStart, fogEnd, sky.dayAmount, scene.timeSeconds);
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
                                                   .geometry = geometryStats(),
                                                   .gpu = gpuTimings(),
                                                   .world = worldStats,
                                                   .width = context.extent().width,
                                                   .height = context.extent().height,
                                                   .sceneWidth = post.sceneExtent().width,
                                                   .sceneHeight = post.sceneExtent().height,
                                                   .msaaSamples = static_cast<std::uint32_t>(post.samples()),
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
        chunks.draw(cmd, frame.slot, cascadeList(cascade));
    });
    context.endLabel(cmd);
}

void Renderer::recordScene(const Frame& frame, const Render::RenderScene& scene)
{
    const VkCommandBuffer cmd = frame.cmd;
    post.beginScene(cmd, kClearColor);

    context.beginLabel(cmd, "sky");
    const Render::CameraView& camera = scene.camera;
    const Render::SkyPush sky{ .forward = camera.forward,
                               .tanHalfFov = std::tan(camera.fovRadians * 0.5f),
                               .right = camera.right,
                               .aspect = camera.aspect,
                               .up = camera.up,
                               .time = scene.timeSeconds,
                               .sunDirection = scene.atmosphere.sunDirection,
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
    chunks.draw(cmd, frame.slot, DrawList::Visible);
    context.endLabel(cmd);

    // The terrain beyond the chunks. It comes after them so that their pixels are drawn first
    // and the depth test spares the hidden ones.
    context.beginLabel(cmd, "distant terrain");
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.distant.get());
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layouts.distant.get(), 0, sets.size(), sets.data(), 0, nullptr);
    farTerrain.draw(cmd, layouts.distant.get(), Render::Frustum(camera.proj * camera.view), scene.originChunk,
                    chunks.completeRadiusChunks());
    context.endLabel(cmd);
    // The distant terrain has push constants of its own, which makes its layout incompatible with
    // the one the chunks use: the sets have to be bound again for the layout that follows.
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layouts.voxel.get(), 0, sets.size(), sets.data(), 0, nullptr);

    // Water last: it blends with everything that is already drawn.
    context.beginLabel(cmd, "water");
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.water.get());
    chunks.draw(cmd, frame.slot, DrawList::Water);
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

    post.endScene(cmd);
}

void Renderer::recordComposite(const Frame& frame, const Render::RenderScene& scene, std::uint32_t overlayVertexCount)
{
    const VkCommandBuffer cmd = frame.cmd;
    post.beginComposite(cmd, frame,
                        { .debugView = static_cast<std::uint32_t>(scene.debugView),
                          .manualSrgb = !context.colorFormatIsSrgb(),
                          .timeSeconds = scene.timeSeconds,
                          .bloom = true });

    // The overlay is drawn at the size of the window, over the finished picture.
    if (overlayVertexCount > 0) {
        context.beginLabel(cmd, "overlay");
        const VkExtent2D extent = context.extent();
        const Render::OverlayPush push{ .viewportSize = { float(extent.width), float(extent.height) } };
        const VkBuffer vertices = frames[frame.slot].overlayVertices.handle();
        const VkDeviceSize offset = 0;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.overlay.get());
        vkCmdPushConstants(cmd, layouts.overlay.get(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
        vkCmdBindVertexBuffers(cmd, 0, 1, &vertices, &offset);
        vkCmdDraw(cmd, overlayVertexCount, 1, 0, 0);
        context.endLabel(cmd);
    }

    post.endComposite(cmd, frame);
}

Render::GeometryStats Renderer::geometryStats() const
{
    Render::GeometryStats stats = chunks.stats();
    const FarTerrainRenderer::Stats& distant = farTerrain.stats();
    stats.distantTiles = distant.tiles;
    stats.distantDrawn = distant.drawn;
    stats.distantBytes = distant.bytes;
    return stats;
}

Render::GpuTimings Renderer::gpuTimings() const
{
    const GpuTimer::Timings& t = timer.timings();
    return { .valid = t.valid,
             .shadowMs = t.shadowMs,
             .sceneMs = t.sceneMs,
             .bloomMs = t.bloomMs,
             .compositeMs = t.compositeMs,
             .totalMs = t.totalMs };
}

}  // namespace Engine::Gfx
