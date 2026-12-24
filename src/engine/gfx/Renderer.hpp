#pragma once

#include "AvatarRenderer.hpp"
#include "BiomeTintMap.hpp"
#include "ChunkRenderer.hpp"
#include "GpuTimer.hpp"
#include "InterfaceTextures.hpp"
#include "MaterialLibrary.hpp"
#include "NoiseTexture.hpp"
#include "Pipelines.hpp"
#include "PostProcess.hpp"
#include "PrecipitationMap.hpp"
#include "Resources.hpp"
#include "ShadowMap.hpp"
#include "SkyMaps.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"
#include "engine/render/Lamps.hpp"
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
    Renderer(VulkanContext& context, Voxel::ChunkManager& world, const GraphicsSettings& settings, const Render::Font& font);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void drawFrame(const Render::RenderScene& scene);
    void worldChanged();

   private:
    struct FrameResources {
        Buffer uniforms;
        Buffer overlayVertices;
        Buffer flames;
        VkDescriptorSet set{};
    };

    PipelineTargets pipelineTargets() const;
    Render::GpuTimings gpuTimings() const;
    Render::GeometryStats geometryStats() const;
    void createFrameResources();
    void writeUniforms(const FrameResources& resources, const Render::RenderScene& scene, const Render::ShadowCascades& cascades) const;
    void writeWeatherUniforms(Render::FrameUniforms& uniforms, const Render::RenderScene& scene) const;
    std::uint32_t writeOverlay(const FrameResources& resources, const Render::RenderScene& scene);
    void recordShadows(const Frame& frame, const Render::ShadowCascades& cascades, std::uint32_t redraw);
    void recordSolids(const Frame& frame, const Render::RenderScene& scene);
    void recordSky(const Frame& frame, const Render::RenderScene& scene);
    void recordTranslucents(const Frame& frame, const Render::RenderScene& scene);
    void recordTarget(VkCommandBuffer cmd, const Render::RenderScene& scene) const;
    void gatherLamps(const FrameResources& resources, const Render::RenderScene& scene);
    void recordComposite(const Frame& frame, const Render::RenderScene& scene, std::uint32_t overlayVertexCount);

    VulkanContext& context;
    Voxel::ChunkManager& world;
    GraphicsSettings settings;
    Uploader uploader;
    ChunkRenderer chunks;
    MaterialLibrary materials;
    InterfaceTextures interfaceTextures;
    AvatarRenderer avatar;
    NoiseTexture noise;
    BiomeTintMap biomeTint;
    PrecipitationMap precipitation;
    ShadowMap shadowMap;
    SkyMaps skyMaps;
    UniqueDescriptorSetLayout frameSetLayout;
    PostProcess post;
    GpuTimer timer;

    UniqueDescriptorPool descriptorPool;
    std::array<FrameResources, kFramesInFlight> frames;

    PipelineLayouts layouts;
    Pipelines pipelines;
    VkFormat pipelineColorFormat = VK_FORMAT_UNDEFINED;

    Render::LampSelection lamps;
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
