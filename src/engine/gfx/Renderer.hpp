#pragma once

#include "ChunkRenderer.hpp"
#include "FarTerrainRenderer.hpp"
#include "GpuTimer.hpp"
#include "MaterialAtlas.hpp"
#include "Pipelines.hpp"
#include "PostProcess.hpp"
#include "Resources.hpp"
#include "ShadowMap.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"
#include "engine/render/RenderScene.hpp"
#include "engine/voxel/ChunkManager.hpp"

#include <array>

namespace Engine::Gfx {

// Draws a RenderScene: cascaded shadow maps, then the sky and the voxel chunks into
// an HDR target, bloom, and a composite pass that tone maps into the swapchain and
// draws the diagnostics overlay and the HUD on top.
class Renderer {
   public:
    // Blocks until the chunks already loaded in world are meshed and uploaded.
    Renderer(VulkanContext& context, Voxel::ChunkManager& world, const GraphicsSettings& settings);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Also streams the world around scene.originChunk.
    void drawFrame(const Render::RenderScene& scene);

   private:
    struct FrameResources {
        Buffer uniforms;
        Buffer overlayVertices;
        VkDescriptorSet set{};
    };

    PipelineTargets pipelineTargets() const;
    Render::GpuTimings gpuTimings() const;
    Render::GeometryStats geometryStats() const;
    void createFrameResources();
    void writeUniforms(const FrameResources& resources, const Render::RenderScene& scene, const Render::ShadowCascades& cascades) const;
    // Returns the number of vertices to draw.
    std::uint32_t writeOverlay(const FrameResources& resources, const Render::RenderScene& scene);
    void recordShadows(const Frame& frame, const Render::ShadowCascades& cascades);
    // The sky, the chunks and the block outline, into the HDR target.
    void recordScene(const Frame& frame, const Render::RenderScene& scene);
    // Tone mapping into the swapchain image, then the overlay.
    void recordComposite(const Frame& frame, const Render::RenderScene& scene, std::uint32_t overlayVertexCount);

    VulkanContext& context;
    Voxel::ChunkManager& world;
    GraphicsSettings settings;
    Uploader uploader;
    ChunkRenderer chunks;
    FarTerrainRenderer farTerrain;
    MaterialAtlas atlas;
    ShadowMap shadowMap;
    PostProcess post;
    GpuTimer timer;

    UniqueDescriptorSetLayout frameSetLayout;
    UniqueDescriptorPool descriptorPool;
    std::array<FrameResources, kFramesInFlight> frames;

    PipelineLayouts layouts;
    Pipelines pipelines;
    VkFormat pipelineColorFormat = VK_FORMAT_UNDEFINED;

    // Counting every block takes a while, so it is not refreshed each frame.
    Voxel::ChunkManagerDebugStats worldStats;
    float worldStatsTime = -1.0f;
    bool overlayOverflowLogged = false;
};

}  // namespace Engine::Gfx
