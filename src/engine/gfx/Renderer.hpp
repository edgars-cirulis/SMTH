#pragma once

#include "AvatarRenderer.hpp"
#include "BiomeTintMap.hpp"
#include "ChunkRenderer.hpp"
#include "GpuTimer.hpp"
#include "MaterialBuffer.hpp"
#include "NoiseTexture.hpp"
#include "Pipelines.hpp"
#include "PostProcess.hpp"
#include "PrecipitationMap.hpp"
#include "Resources.hpp"
#include "ShadowMap.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"
#include "engine/render/RenderScene.hpp"
#include "engine/voxel/ChunkManager.hpp"

#include "engine/render/DynamicResolution.hpp"
#include "engine/render/ShadowSchedule.hpp"

#include <array>
#include <chrono>
#include <optional>

namespace Engine::Gfx {
class Renderer {
   public:
    Renderer(VulkanContext& context, Voxel::ChunkManager& world, const GraphicsSettings& settings);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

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
    void writeWeatherUniforms(Render::FrameUniforms& uniforms, const Render::RenderScene& scene) const;
    std::uint32_t writeOverlay(const FrameResources& resources, const Render::RenderScene& scene);
    void recordShadows(const Frame& frame, const Render::RenderScene& scene, const Render::ShadowCascades& cascades, std::uint32_t redraw);
    void recordScene(const Frame& frame, const Render::RenderScene& scene);
    void recordComposite(const Frame& frame, const Render::RenderScene& scene, std::uint32_t overlayVertexCount);

    VulkanContext& context;
    Voxel::ChunkManager& world;
    GraphicsSettings settings;
    Uploader uploader;
    ChunkRenderer chunks;
    MaterialBuffer materials;
    AvatarRenderer avatar;
    NoiseTexture noise;
    BiomeTintMap biomeTint;
    PrecipitationMap precipitation;
    ShadowMap shadowMap;
    PostProcess post;
    GpuTimer timer;

    UniqueDescriptorSetLayout frameSetLayout;
    UniqueDescriptorPool descriptorPool;
    std::array<FrameResources, kFramesInFlight> frames;

    PipelineLayouts layouts;
    Pipelines pipelines;
    VkFormat pipelineColorFormat = VK_FORMAT_UNDEFINED;

    Render::ShadowSchedule shadowSchedule;
    std::uint32_t lastShadowRedraw = 0;
    std::optional<Render::DynamicResolution> dynamicResolution;
    std::chrono::steady_clock::time_point lastFrameTime{};

    glm::mat4 frameProjection{ 1.0f };
    glm::mat4 previousProjection{ 1.0f };
    glm::mat4 previousView{ 1.0f };
    Voxel::Int3 previousOrigin{};
    bool hasPrevious = false;
    std::uint32_t frameCounter = 0;

    Voxel::ChunkManagerDebugStats worldStats;
    float worldStatsTime = -1.0f;
    bool overlayOverflowLogged = false;
};
}
