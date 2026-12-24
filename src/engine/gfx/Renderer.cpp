#include "Renderer.hpp"

#include "VulkanCheck.hpp"
#include "engine/core/Log.hpp"
#include "engine/render/Atmosphere.hpp"
#include "engine/render/DiagnosticsOverlay.hpp"
#include "engine/render/ShaderInterface.hpp"
#include "engine/render/TemporalMath.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>

namespace Engine::Gfx {
namespace {
constexpr std::size_t kOverlayVertexCapacity = 96 * 1024;
constexpr float kWorldStatsInterval = 0.25f;
constexpr std::uint32_t kMaxDrops = 15000;
constexpr std::uint32_t kMaxSplashes = 1400;
constexpr std::uint32_t kFrameTextures = 6;
constexpr float kShadowTapsTemporal = 4.0f;
constexpr float kShadowTapsStill = 9.0f;
constexpr VkClearColorValue kClearColor{ { 0.05f, 0.06f, 0.08f, 1.0f } };

UniqueDescriptorSetLayout createFrameSetLayout(VkDevice device)
{
    constexpr VkShaderStageFlags kStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    std::array<VkDescriptorSetLayoutBinding, 1 + kFrameTextures> bindings{};
    bindings[0] = { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, kStages, nullptr };
    for (std::uint32_t i = 1; i <= kFrameTextures; ++i)
        bindings[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, kStages, nullptr };
    return createDescriptorSetLayout(device, bindings);
}
}

Renderer::Renderer(VulkanContext& context, Voxel::ChunkManager& world, const GraphicsSettings& settings, const Render::Font& font)
    : context(context)
    , world(world)
    , settings(settings)
    , uploader(context)
    , chunks(context, uploader, world, settings)
    , materials(context, uploader)
    , interfaceTextures(context, uploader, font, materials.colorTexture())
    , avatar(context)
    , noise(context, uploader)
    , biomeTint(context)
    , precipitation(context)
    , shadowMap(context, static_cast<std::uint32_t>(settings.shadowResolution))
    , skyMaps(context)
    , frameSetLayout(createFrameSetLayout(context.device()))
    , post(context, settings, frameSetLayout.get())
    , timer(context)
{
    if (settings.dynamicResolution)
        dynamicResolution.emplace(settings.renderScale, 1000.0f / static_cast<float>(settings.targetFps));
    createFrameResources();
    layouts = createPipelineLayouts(context.device(), frameSetLayout.get(), materials.setLayout(), post.sceneSetLayout(),
                                    interfaceTextures.setLayout());
    skyMaps.createPipelines(frameSetLayout.get());
    pipelines = createPipelines(context, layouts, pipelineTargets());
    pipelineColorFormat = context.colorFormat();
    logInfo("Renderer ready on {}", context.deviceName());
}

PipelineTargets Renderer::pipelineTargets() const
{
    return { .sceneFormat = PostProcess::kHdrFormat,
             .dataFormat = PostProcess::kDataFormat,
             .sceneSamples = post.samples(),
             .outputFormat = context.colorFormat() };
}

Renderer::~Renderer()
{
    context.waitIdle();
}

void Renderer::createFrameResources()
{
    const VkDevice device = context.device();

    const std::array<VkDescriptorPoolSize, 2> sizes{ {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kFramesInFlight },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kFramesInFlight * kFrameTextures },
    } };
    descriptorPool = createDescriptorPool(device, kFramesInFlight, sizes);

    constexpr VkMemoryPropertyFlags kHostMemory = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (FrameResources& frame : frames) {
        frame.uniforms = Buffer(context.deviceRef(), sizeof(Render::FrameUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, kHostMemory);
        frame.overlayVertices = Buffer(context.deviceRef(), sizeof(Render::OverlayVertex) * kOverlayVertexCapacity,
                                       VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, kHostMemory);
        frame.flames =
            Buffer(context.deviceRef(), sizeof(Render::FlameInstance) * Render::kMaxFlames, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, kHostMemory);
        frame.set = allocateDescriptorSet(device, descriptorPool.get(), frameSetLayout.get());

        const VkDescriptorBufferInfo uniforms{ frame.uniforms.handle(), 0, sizeof(Render::FrameUniforms) };
        const std::array<VkDescriptorImageInfo, kFrameTextures> textures{ {
            { shadowMap.sampler(), shadowMap.view(), VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL },
            { noise.sampler(), noise.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { biomeTint.sampler(), biomeTint.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { precipitation.sampler(), precipitation.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { skyMaps.sampler(), skyMaps.reflectionView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { skyMaps.sampler(), skyMaps.cloudShadeView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        } };
        std::array<VkWriteDescriptorSet, 1 + kFrameTextures> writes{};
        writes[0] = { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                      .dstSet = frame.set,
                      .dstBinding = 0,
                      .descriptorCount = 1,
                      .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                      .pBufferInfo = &uniforms };
        for (std::uint32_t i = 0; i < kFrameTextures; ++i)
            writes[i + 1] = { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                              .dstSet = frame.set,
                              .dstBinding = i + 1,
                              .descriptorCount = 1,
                              .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              .pImageInfo = &textures[i] };
        vkUpdateDescriptorSets(device, static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }
}

void Renderer::worldChanged()
{
    chunks.clear();
    biomeTint.reset();
    precipitation.reset();
    shadowSchedule = {};
    hasPrevious = false;
}

void Renderer::drawFrame(const Render::RenderScene& scene)
{
    if (context.extent().width != post.windowExtent().width || context.extent().height != post.windowExtent().height) {
        context.waitIdle();
        post.resize();
    }
    if (context.colorFormat() != pipelineColorFormat) {
        context.waitIdle();
        pipelines = createPipelines(context, layouts, pipelineTargets());
        post.rebuildPipelines();
        pipelineColorFormat = context.colorFormat();
    }

    const std::optional<Frame> frame = context.beginFrame();
    if (!frame)
        return;
    const FrameResources& resources = frames[frame->slot];
    timer.collect(frame->slot);

    const Render::CameraView& camera = scene.camera;
    chunks.setCaveCulling(scene.caveCulling);
    chunks.update(scene.originChunk, scene.covered);
    chunks.prepareFrame(scene.originChunk, Render::Frustum(camera.proj * camera.view), camera.position);

    if (dynamicResolution) {
        const auto now = std::chrono::steady_clock::now();
        const float seconds =
            lastFrameTime.time_since_epoch().count() == 0 ? 0.0f : std::chrono::duration<float>(now - lastFrameTime).count();
        lastFrameTime = now;
        const float wanted = dynamicResolution->update(timer.timings().valid ? timer.timings().totalMs : 0.0f, std::min(seconds, 0.25f));
        if (std::abs(wanted - post.renderScale()) > 1.0e-4f) {
            context.waitIdle();
            post.setRenderScale(wanted);
        }
    }

    const VkExtent2D sceneSize = post.sceneExtent();
    const bool temporal = post.temporalEnabled() && scene.debugView == Render::DebugView::Off;
    const glm::vec2 jitter = temporal ? Render::jitterOffset(frameCounter) : glm::vec2(0.0f);
    frameProjection = Render::jitteredProjection(camera.proj, jitter, sceneSize.width, sceneSize.height);

    const Render::ShadowCascades fitted = Render::fitShadowCascades(camera, scene.sun.direction, chunks.bounds(), shadowMap.resolution());
    const Render::ShadowSchedule::Plan shadowPlan = shadowSchedule.plan(fitted, scene.sun.direction, settings.shadowStagger);
    const Render::ShadowCascades& cascades = shadowPlan.cascades;
    lastShadowRedraw = shadowPlan.redraw;
    chunks.buildDrawLists(frame->slot, cascades.viewProj, shadowPlan.redraw, scene.sun.direction);
    gatherLamps(resources, scene);
    writeUniforms(resources, scene, cascades);
    AvatarRenderer::Groups moving{ .figures = scene.figures, .props = scene.props };
    if (scene.avatar)
        moving.body = scene.avatar->parts;
    avatar.upload(frame->slot, moving);
    const std::uint32_t overlayVertexCount = writeOverlay(resources, scene);

    biomeTint.update(frame->cmd, frame->slot, Voxel::terrainModel(world.overworldConfig()),
                     double(scene.originChunk.x * Voxel::ChunkSize) + double(camera.position.x),
                     double(scene.originChunk.z * Voxel::ChunkSize) + double(camera.position.z));

    precipitation.update(frame->cmd, frame->slot, world, double(scene.originChunk.x * Voxel::ChunkSize) + double(camera.position.x),
                         double(camera.position.y), double(scene.originChunk.z * Voxel::ChunkSize) + double(camera.position.z),
                         scene.weather.precipitation() > 0.01f);

    timer.begin(frame->cmd, frame->slot);
    recordShadows(*frame, cascades, shadowPlan.redraw);
    timer.mark(frame->cmd, frame->slot, GpuTimer::ShadowsDone);
    const VkDescriptorSet frameSet = resources.set;
    skyMaps.record(frame->cmd, frameSet);
    recordSolids(*frame, scene);
    timer.mark(frame->cmd, frame->slot, GpuTimer::VoxelsDone);
    post.recordClouds(frame->cmd, frameSet, frameProjection);
    recordSky(*frame, scene);
    timer.mark(frame->cmd, frame->slot, GpuTimer::SkyDone);

    const glm::vec3 originShift = glm::vec3(float((scene.originChunk.x - previousOrigin.x) * Voxel::ChunkSize), 0.0f,
                                            float((scene.originChunk.z - previousOrigin.z) * Voxel::ChunkSize));
    const PostProcess::EffectParams effects{
        .projection = frameProjection,
        .steadyProjection = camera.proj,
        .reproject = hasPrevious ? Render::reprojectionMatrix(previousProjection, previousView, originShift, camera.view) : glm::mat4(1.0f),
        .precipitation = scene.weather.precipitation(),
        .timeSeconds = scene.timeSeconds,
        .frameIndex = frameCounter,
        .plain = scene.debugView != Render::DebugView::Off,
    };
    post.recordLighting(frame->cmd, frameSet, effects);
    timer.mark(frame->cmd, frame->slot, GpuTimer::LightingDone);
    recordTranslucents(*frame, scene);
    timer.mark(frame->cmd, frame->slot, GpuTimer::WaterDone);
    post.recordTemporal(frame->cmd, frameSet, effects);
    previousProjection = camera.proj;
    previousView = camera.view;
    previousOrigin = scene.originChunk;
    hasPrevious = true;
    ++frameCounter;
    timer.mark(frame->cmd, frame->slot, GpuTimer::EffectsDone);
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
    uniforms.proj = frameProjection;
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
    const Render::FogRange fog = Render::terrainFogRange(float(settings.viewDistanceChunks * Voxel::ChunkSize), sky.fogScale);
    uniforms.fogRange = glm::vec4(fog.start, fog.end, sky.dayAmount, scene.timeSeconds);
    const bool temporal = post.temporalEnabled() && scene.debugView == Render::DebugView::Off;
    uniforms.ambientSky = glm::vec4(sky.ambientSky, temporal ? float(frameCounter % 64u) : 0.0f);
    uniforms.ambientGround = glm::vec4(sky.ambientGround, temporal ? kShadowTapsTemporal : kShadowTapsStill);
    uniforms.worldOrigin =
        glm::vec4(float(scene.originChunk.x * Voxel::ChunkSize), 0.0f, float(scene.originChunk.z * Voxel::ChunkSize), 0.0f);
    uniforms.weather = glm::vec4(scene.weather.rain, scene.weather.snow, scene.weather.wetness, scene.weather.snowCover);
    const float shaftSteps =
        settings.volumetricLight == VolumetricLight::High ? 16.0f : (settings.volumetricLight == VolumetricLight::Low ? 8.0f : 0.0f);
    uniforms.weatherSky = glm::vec4(0.20f * scene.weather.overcast, sky.cameraSky, sky.hazeHeight, shaftSteps);
    uniforms.airLight = glm::vec4(sky.airLight, sky.hazeDensity * settings.hazeAmount);
    uniforms.airDirection = glm::vec4(sky.sunDirection, glm::dot(sky.airDirection, sky.sunDirection) >= 0.0f ? 1.0f : -1.0f);
    uniforms.lampInfo = { static_cast<float>(lamps.lampCount()), lamps.carried() ? 1.0f : 0.0f, 0.0f, 0.0f };
    std::copy(lamps.spots().begin(), lamps.spots().end(), uniforms.lampSpots);
    std::copy(lamps.glow().begin(), lamps.glow().end(), uniforms.lampGlow);
    writeWeatherUniforms(uniforms, scene);
    resources.uniforms.write(&uniforms, sizeof(uniforms));
}

void Renderer::writeWeatherUniforms(Render::FrameUniforms& uniforms, const Render::RenderScene& scene) const
{
    const Render::WeatherState& weather = scene.weather;
    const Render::WindState& wind = weather.wind;
    uniforms.wind = glm::vec4(wind.directionX, wind.speed, wind.directionZ, wind.strength());
    constexpr double kRainDriftPerAirDrift = 1.2;
    constexpr double kRainDriftPeriod = 96.0;
    uniforms.windDrift = glm::vec4(float(weather.cloudDriftX), float(weather.cloudDriftZ),
                                   float(std::fmod(weather.airDriftX * kRainDriftPerAirDrift, kRainDriftPeriod)),
                                   float(std::fmod(weather.airDriftZ * kRainDriftPerAirDrift, kRainDriftPeriod)));
    uniforms.storm = glm::vec4(wind.gust, wind.meanStrength(), weather.thunder, weather.flash);

    const double cameraX = double(scene.originChunk.x * Voxel::ChunkSize) + double(scene.camera.position.x);
    const double cameraZ = double(scene.originChunk.z * Voxel::ChunkSize) + double(scene.camera.position.z);
    glm::vec4* strikes[Render::kStrikeSlots] = { &uniforms.strikeA, &uniforms.strikeB };
    float seeds[Render::kStrikeSlots]{};
    float glows[Render::kStrikeSlots]{};
    for (std::size_t i = 0; i < Render::kStrikeSlots; ++i) {
        const Render::Strike& strike = weather.strikes[i];
        if (!strike.active)
            continue;
        *strikes[i] =
            glm::vec4(float(strike.x - cameraX), strike.groundY - scene.camera.position.y, float(strike.z - cameraZ), strike.bolt);
        seeds[i] = float(strike.seed & 0xffffffu) / 16777216.0f;
        glows[i] = strike.glow;
    }
    uniforms.strikeInfo = glm::vec4(seeds[0], seeds[1], glows[0], glows[1]);
}

void Renderer::gatherLamps(const FrameResources& resources, const Render::RenderScene& scene)
{
    lamps.clear();
    chunks.collectLamps(scene.camera.position, lamps);
    if (scene.heldLamp)
        lamps.add(*scene.heldLamp, scene.camera.position);
    lamps.finish(scene.timeSeconds);
    resources.flames.write(lamps.flames().data(), lamps.flames().size_bytes());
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
                                               });
    }
    std::size_t count = 0;
    for (std::span<const Render::OverlayVertex> layer : { scene.screen, std::span<const Render::OverlayVertex>(canvas.vertices()) }) {
        const std::size_t room = kOverlayVertexCapacity - kOverlayVertexCapacity % 3 - count;
        if (layer.size() > room) {
            layer = layer.first(room);
            if (!overlayOverflowLogged)
                logWarning("The overlay is larger than its vertex buffer and was clipped");
            overlayOverflowLogged = true;
        }
        if (!layer.empty())
            std::memcpy(resources.overlayVertices.mapped() + count * sizeof(Render::OverlayVertex), layer.data(), layer.size_bytes());
        count += layer.size();
    }
    return static_cast<std::uint32_t>(count);
}

void Renderer::recordShadows(const Frame& frame, const Render::ShadowCascades& cascades, std::uint32_t redraw)
{
    const VkCommandBuffer cmd = frame.cmd;
    const VkPipelineLayout layout = layouts.voxel.get();
    context.beginLabel(cmd, "shadow cascades");

    const std::array<VkDescriptorSet, 2> sets{ frames[frame.slot].set, materials.set() };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, static_cast<uint32_t>(sets.size()), sets.data(), 0, nullptr);

    shadowMap.render(cmd, redraw, [&](std::uint32_t cascade) {
        vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, offsetof(Render::VoxelPush, shadowViewProj), sizeof(glm::mat4),
                           &cascades.viewProj[cascade]);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.shadowSolid.get());
        chunks.draw(cmd, frame.slot, shadowSolidList(cascade));
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.shadowCutout.get());
        chunks.draw(cmd, frame.slot, shadowCutoutList(cascade));
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.avatarShadow.get());
        avatar.drawBody(cmd, frame.slot);
        avatar.drawFigures(cmd, frame.slot);
    });
    context.endLabel(cmd);
}

void Renderer::recordSolids(const Frame& frame, const Render::RenderScene& scene)
{
    const VkCommandBuffer cmd = frame.cmd;
    post.beginSolids(cmd, kClearColor);
    context.beginLabel(cmd, "voxels");
    const std::array<VkDescriptorSet, 2> sets{ frames[frame.slot].set, materials.set() };
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.voxelSolid.get());
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layouts.voxel.get(), 0, static_cast<uint32_t>(sets.size()), sets.data(),
                            0, nullptr);
    chunks.draw(cmd, frame.slot, DrawList::Solid);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.voxelCutout.get());
    chunks.draw(cmd, frame.slot, DrawList::Cutout);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.avatar.get());
    if (scene.avatar && scene.avatar->inScene)
        avatar.drawBody(cmd, frame.slot);
    avatar.drawFigures(cmd, frame.slot);
    avatar.drawProps(cmd, frame.slot);
    context.endLabel(cmd);
    post.endSolids(cmd);
}

void Renderer::recordSky(const Frame& frame, const Render::RenderScene& scene)
{
    const VkCommandBuffer cmd = frame.cmd;
    const Render::CameraView& camera = scene.camera;
    post.beginSky(cmd);
    context.beginLabel(cmd, "sky");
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
    const std::array<VkDescriptorSet, 2> sets{ frames[frame.slot].set, post.sceneSet() };
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.sky.get());
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layouts.sky.get(), 0, static_cast<uint32_t>(sets.size()), sets.data(), 0,
                            nullptr);
    vkCmdPushConstants(cmd, layouts.sky.get(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(sky), &sky);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    context.endLabel(cmd);
    post.endSky(cmd);
}

void Renderer::recordTranslucents(const Frame& frame, const Render::RenderScene& scene)
{
    const VkCommandBuffer cmd = frame.cmd;
    const bool water = chunks.hasDraws(frame.slot, DrawList::Water);
    post.beginTranslucents(cmd, water);
    const std::array<VkDescriptorSet, 3> sets{ frames[frame.slot].set, materials.set(), post.sceneSet() };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layouts.translucent.get(), 0, static_cast<uint32_t>(sets.size()),
                            sets.data(), 0, nullptr);
    if (water) {
        context.beginLabel(cmd, "water");
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.water.get());
        chunks.draw(cmd, frame.slot, DrawList::Water);
        context.endLabel(cmd);
    }
    if (scene.target && !scene.target->boxes.empty())
        recordTarget(cmd, scene);
    if (const auto flames = static_cast<std::uint32_t>(lamps.flames().size()); flames > 0) {
        context.beginLabel(cmd, "flames");
        const VkBuffer instances = frames[frame.slot].flames.handle();
        const VkDeviceSize start = 0;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.flames.get());
        vkCmdBindVertexBuffers(cmd, 0, 1, &instances, &start);
        vkCmdDraw(cmd, Render::kFlameVertexCount, flames, 0, 0);
        context.endLabel(cmd);
    }
    if (const float falling = scene.weather.precipitation(); falling > 0.01f) {
        context.beginLabel(cmd, "precipitation");
        if (scene.weather.rain > 0.01f) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.splashes.get());
            vkCmdDraw(cmd, 6, static_cast<std::uint32_t>(float(kMaxSplashes) * scene.weather.rain), 0, 0);
        }
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.precipitation.get());
        vkCmdDraw(cmd, 6, std::min(kMaxDrops, static_cast<std::uint32_t>(float(kMaxDrops) * falling) + 200u), 0, 0);
        context.endLabel(cmd);
    }
    post.endTranslucents(cmd);
}

void Renderer::recordTarget(VkCommandBuffer cmd, const Render::RenderScene& scene) const
{
    context.beginLabel(cmd, "aimed block");
    const Voxel::Int3 block = scene.target->block;
    const Voxel::Int3 origin = scene.originChunk;
    const VkExtent2D sceneSize = post.sceneExtent();
    const float halfWidthPixels = std::max(1.0f, float(sceneSize.height) / 800.0f);
    const bool cracked = scene.target->broken > 0.0f;
    if (!cracked)
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.outline.get());
    for (const Voxel::Box& box : scene.target->boxes) {
        const Render::OutlinePush outline{
            .viewProj = frameProjection * scene.camera.view,
            .block = { float(block.x - origin.x * Voxel::ChunkSize) + float(box.x0) / 16.0f, float(block.y) + float(box.y0) / 16.0f,
                       float(block.z - origin.z * Voxel::ChunkSize) + float(box.z0) / 16.0f, 0.0f },
            .camera = { scene.camera.position, halfWidthPixels },
            .viewport = { float(sceneSize.width), float(sceneSize.height) },
            .size = { float(box.x1 - box.x0) / 16.0f, float(box.y1 - box.y0) / 16.0f, float(box.z1 - box.z0) / 16.0f, scene.target->broken }
        };
        vkCmdPushConstants(cmd, layouts.outline.get(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(outline), &outline);
        if (cracked) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.cracks.get());
            vkCmdDraw(cmd, AvatarRenderer::kVerticesPerPart, 1, 0, 0);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.outline.get());
        }
        vkCmdDraw(cmd, Render::kOutlineVertexCount, 1, 0, 0);
    }
    context.endLabel(cmd);
}

void Renderer::recordComposite(const Frame& frame, const Render::RenderScene& scene, std::uint32_t overlayVertexCount)
{
    const VkCommandBuffer cmd = frame.cmd;
    post.beginComposite(cmd, frame,
                        { .debugView = static_cast<std::uint32_t>(scene.debugView), .manualSrgb = !context.colorFormatIsSrgb() });

    if (overlayVertexCount > 0) {
        context.beginLabel(cmd, "overlay");
        const VkExtent2D extent = context.extent();
        const Render::OverlayPush push{ .viewportSize = { float(extent.width), float(extent.height) },
                                        .manualSrgb = context.colorFormatIsSrgb() ? 0u : 1u };
        const VkBuffer vertices = frames[frame.slot].overlayVertices.handle();
        const VkDeviceSize offset = 0;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines.overlay.get());
        const VkDescriptorSet set = interfaceTextures.set();
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layouts.overlay.get(), 0, 1, &set, 0, nullptr);
        vkCmdPushConstants(cmd, layouts.overlay.get(), VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdBindVertexBuffers(cmd, 0, 1, &vertices, &offset);
        vkCmdDraw(cmd, overlayVertexCount, 1, 0, 0);
        context.endLabel(cmd);
    }

    post.endComposite(cmd, frame);
}

Render::GeometryStats Renderer::geometryStats() const
{
    Render::GeometryStats stats = chunks.stats();
    stats.shadowCascadesDrawn = static_cast<std::uint32_t>(std::popcount(lastShadowRedraw));
    return stats;
}

Render::GpuTimings Renderer::gpuTimings() const
{
    const GpuTimer::Timings& t = timer.timings();
    return { .valid = t.valid,
             .shadowMs = t.shadowMs,
             .sceneMs = t.sceneMs,
             .voxelsMs = t.voxelsMs,
             .skyMs = t.skyMs,
             .waterMs = t.waterMs,
             .effectsMs = t.effectsMs,
             .bloomMs = t.bloomMs,
             .compositeMs = t.compositeMs,
             .totalMs = t.totalMs };
}
}
