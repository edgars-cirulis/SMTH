#pragma once

#include "Pipelines.hpp"
#include "Resources.hpp"
#include "VulkanContext.hpp"
#include "engine/core/Settings.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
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
        bool skip = false;
    };

    PostProcess(VulkanContext& context, const GraphicsSettings& settings);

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
    bool effectsEnabled() const noexcept { return occlusionEnabled() || reflectionsEnabled() || temporalEnabled(); }

    void beginScene(VkCommandBuffer cmd, const VkClearColorValue& clearColor);
    void endScene(VkCommandBuffer cmd);
    void recordEffects(VkCommandBuffer cmd, const EffectParams& params);
    void recordBloom(VkCommandBuffer cmd);
    void beginComposite(VkCommandBuffer cmd, const Frame& frame, const CompositeParams& params);
    void endComposite(VkCommandBuffer cmd, const Frame& frame);

   private:
    enum Source : std::size_t { Resolved, Lit, HistoryA, HistoryB, SourceCount };

    struct BloomLevel {
        Image image;
        VkExtent2D extent{};
    };

    void createTargets();
    void writeDescriptors();
    void barrierToSampled(VkCommandBuffer cmd, VkImage image) const;
    void barrierToTarget(VkCommandBuffer cmd, VkImage image) const;
    void drawEffect(VkCommandBuffer cmd, VkPipeline pipeline, VkDescriptorSet set, VkImageView target, VkExtent2D extent, const void* push);
    VkImageView sourceView(Source source) const;

    VulkanContext& context;
    GraphicsSettings settings;
    float renderScale_ = 1.0f;
    VkSampleCountFlagBits sampleCount = VK_SAMPLE_COUNT_1_BIT;
    VkResolveModeFlagBits depthResolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
    VkExtent2D windowSize{};
    VkExtent2D sceneSize{};
    VkExtent2D occlusionSize{};

    Image depth;
    Image depthResolved;
    Image msaaColor;
    Image resolved;
    Image msaaData;
    Image data;
    Image lit;
    std::array<Image, 2> occlusion;
    std::array<Image, 2> history;
    std::vector<BloomLevel> bloomLevels;
    std::vector<VkImageMemoryBarrier2> bloomBarriers;

    UniqueSampler sampler;
    UniqueSampler pointSampler;
    UniqueDescriptorSetLayout setLayout;
    UniqueDescriptorSetLayout effectSetLayout;
    UniqueDescriptorPool descriptorPool;
    std::vector<VkDescriptorSet> downSets;
    std::vector<VkDescriptorSet> upSets;
    std::array<VkDescriptorSet, SourceCount> bloomSourceSets{};
    std::array<VkDescriptorSet, SourceCount> compositeSets{};
    std::array<VkDescriptorSet, SourceCount> compositePlainSets{};
    VkDescriptorSet occlusionSet{};
    VkDescriptorSet blurHorizontalSet{};
    VkDescriptorSet blurVerticalSet{};
    std::array<VkDescriptorSet, 2> lightingSets{};
    std::array<std::array<VkDescriptorSet, 2>, 2> temporalSets{};
    UniquePipelineLayout layout;
    UniquePipelineLayout effectLayout;
    UniquePipeline downPipeline;
    UniquePipeline upPipeline;
    UniquePipeline compositePipeline;
    UniquePipeline occlusionPipeline;
    UniquePipeline blurPipeline;
    UniquePipeline lightingPipeline;
    UniquePipeline temporalPipeline;

    Source finalSource = Resolved;
    std::uint32_t historyIndex = 0;
    bool historyValid = false;
    bool historyLayoutReady = false;
};
}
