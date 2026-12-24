#pragma once

#include "Pipelines.hpp"
#include "Resources.hpp"
#include "VulkanContext.hpp"
#include "engine/core/Settings.hpp"
#include "engine/render/ShaderInterface.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <span>
#include <vector>

namespace Engine::Gfx {
class PostProcess {
   public:
    static constexpr VkFormat kHdrFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
    static constexpr VkFormat kDataFormat = VK_FORMAT_R8G8B8A8_UNORM;
    static constexpr VkFormat kOcclusionFormat = VK_FORMAT_R8_UNORM;
    static constexpr std::uint32_t kMaxBloomLevels = 6;

    struct CompositeParams {
        std::uint32_t debugView = 0;
        bool manualSrgb = false;
    };

    struct EffectParams {
        glm::mat4 projection{ 1.0f };
        glm::mat4 steadyProjection{ 1.0f };
        glm::mat4 reproject{ 1.0f };
        float precipitation = 0.0f;
        float timeSeconds = 0.0f;
        std::uint32_t frameIndex = 0;
        bool plain = false;
    };

    PostProcess(VulkanContext& context, const GraphicsSettings& settings, VkDescriptorSetLayout frameSet);

    PostProcess(const PostProcess&) = delete;
    PostProcess& operator=(const PostProcess&) = delete;

    void resize();
    bool setRenderScale(float scale);
    void rebuildPipelines();

    VkExtent2D windowExtent() const noexcept { return windowSize; }
    VkExtent2D sceneExtent() const noexcept { return sceneSize; }
    float renderScale() const noexcept { return renderScale_; }
    VkSampleCountFlagBits samples() const noexcept { return sampleCount; }
    bool bloomEnabled() const noexcept { return settings.bloom && settings.bloomStrength > 0.0f && !bloomLevels.empty(); }
    bool occlusionEnabled() const noexcept { return settings.ambientOcclusion > 0.0f; }
    bool reflectionsEnabled() const noexcept { return settings.reflections; }
    bool temporalEnabled() const noexcept { return settings.temporalAa; }
    VkDescriptorSetLayout sceneSetLayout() const noexcept { return sceneLayout.get(); }
    VkDescriptorSet sceneSet() const noexcept { return sceneDescriptor; }

    void beginSolids(VkCommandBuffer cmd, const VkClearColorValue& clearColor);
    void endSolids(VkCommandBuffer cmd);
    void recordClouds(VkCommandBuffer cmd, VkDescriptorSet frameSet, const glm::mat4& projection);
    void beginSky(VkCommandBuffer cmd);
    void endSky(VkCommandBuffer cmd);
    void recordLighting(VkCommandBuffer cmd, VkDescriptorSet frameSet, const EffectParams& params);
    void beginTranslucents(VkCommandBuffer cmd, bool keepBackground);
    void endTranslucents(VkCommandBuffer cmd);
    void recordTemporal(VkCommandBuffer cmd, VkDescriptorSet frameSet, const EffectParams& params);
    void recordBloom(VkCommandBuffer cmd);
    void beginComposite(VkCommandBuffer cmd, const Frame& frame, const CompositeParams& params);
    void endComposite(VkCommandBuffer cmd, const Frame& frame);

   private:
    enum Source : std::size_t { Lit, HistoryA, HistoryB, SourceCount };

    struct BloomLevel {
        Image image;
        VkExtent2D extent{};
    };

    void createTargets();
    void writeDescriptors();
    bool multisampled() const noexcept { return sampleCount != VK_SAMPLE_COUNT_1_BIT; }
    Render::EffectPush scenePush(const glm::mat4& projection) const;
    void beginPass(VkCommandBuffer cmd,
                   std::span<const VkRenderingAttachmentInfo> colors,
                   const VkRenderingAttachmentInfo* depth,
                   VkExtent2D extent);
    void drawEffect(VkCommandBuffer cmd,
                    VkPipeline pipeline,
                    VkDescriptorSet frameSet,
                    VkDescriptorSet set,
                    const Image& target,
                    VkExtent2D extent,
                    const Render::EffectPush& push);
    VkImageView sourceView(Source source) const;

    VulkanContext& context;
    GraphicsSettings settings;
    float renderScale_ = 1.0f;
    VkSampleCountFlagBits sampleCount = VK_SAMPLE_COUNT_1_BIT;
    VkResolveModeFlagBits depthResolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
    VkExtent2D windowSize{};
    VkExtent2D sceneSize{};
    VkExtent2D halfSize{};

    Image msaaColor;
    Image msaaData;
    Image msaaDepth;
    Image solid;
    Image data;
    Image solidDepth;
    Image frontDepth;
    Image clouds;
    Image air;
    Image lit;
    std::array<Image, 2> occlusion;
    std::array<Image, 2> history;
    std::vector<BloomLevel> bloomLevels;
    std::vector<VkImageMemoryBarrier2> bloomBarriers;

    UniqueSampler sampler;
    UniqueSampler pointSampler;
    UniqueDescriptorSetLayout setLayout;
    UniqueDescriptorSetLayout effectSetLayout;
    UniqueDescriptorSetLayout sceneLayout;
    UniqueDescriptorPool descriptorPool;
    std::vector<VkDescriptorSet> downSets;
    std::vector<VkDescriptorSet> upSets;
    std::array<VkDescriptorSet, SourceCount> bloomSourceSets{};
    std::array<VkDescriptorSet, SourceCount> compositeSets{};
    std::array<VkDescriptorSet, SourceCount> compositePlainSets{};
    VkDescriptorSet solidSet{};
    VkDescriptorSet blurHorizontalSet{};
    VkDescriptorSet blurVerticalSet{};
    VkDescriptorSet lightingSet{};
    VkDescriptorSet sceneDescriptor{};
    std::array<VkDescriptorSet, 2> temporalSets{};
    UniquePipelineLayout layout;
    UniquePipelineLayout effectLayout;
    UniquePipeline downPipeline;
    UniquePipeline upPipeline;
    UniquePipeline compositePipeline;
    UniquePipeline occlusionPipeline;
    UniquePipeline blurPipeline;
    UniquePipeline cloudPipeline;
    UniquePipeline airPipeline;
    UniquePipeline lightingPipeline;
    UniquePipeline temporalPipeline;

    Source finalSource = Lit;
    std::uint32_t historyIndex = 0;
    bool historyValid = false;
    bool historyLayoutReady = false;
};
}
