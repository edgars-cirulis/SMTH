#pragma once

#include "ChunkRenderer.hpp"
#include "MaterialAtlas.hpp"
#include "Pipelines.hpp"
#include "Resources.hpp"
#include "ShadowMap.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"
#include "engine/render/RenderScene.hpp"
#include "engine/voxel/ChunkManager.hpp"

#include <array>

namespace Engine::Gfx {

// Draws a RenderScene: cascaded shadow maps, then sky, voxel chunks and the
// diagnostics overlay.
class Renderer {
   public:
    // Blocks until the chunks already loaded in world are meshed and uploaded.
    Renderer(VulkanContext& context, Voxel::ChunkManager& world);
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

    void createFrameResources();
    void writeUniforms(const FrameResources& resources, const Render::RenderScene& scene, const Render::ShadowCascades& cascades) const;
    // Returns the number of vertices to draw.
    std::uint32_t writeOverlay(const FrameResources& resources, const Render::RenderScene& scene);
    void recordShadows(const Frame& frame, const Render::ShadowCascades& cascades);
    void recordMainPass(const Frame& frame, const Render::RenderScene& scene, std::uint32_t overlayVertexCount);

    VulkanContext& context;
    Voxel::ChunkManager& world;
    Uploader uploader;
    ChunkRenderer chunks;
    MaterialAtlas atlas;
    ShadowMap shadowMap;

    UniqueDescriptorSetLayout frameSetLayout;
    UniqueDescriptorPool descriptorPool;
    std::array<FrameResources, kFramesInFlight> frames;

    PipelineLayouts layouts;
    Pipelines pipelines;
    VkFormat pipelineColorFormat = VK_FORMAT_UNDEFINED;
    VkSampleCountFlagBits pipelineSamples = VK_SAMPLE_COUNT_1_BIT;

    // Counting every block takes a while, so it is not refreshed each frame.
    Voxel::ChunkManagerDebugStats worldStats;
    float worldStatsTime = -1.0f;
    bool overlayOverflowLogged = false;
};

}  // namespace Engine::Gfx
