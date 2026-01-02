#pragma once

#include "Pipelines.hpp"
#include "Resources.hpp"
#include "VulkanContext.hpp"
#include "engine/core/Settings.hpp"

#include <cstdint>
#include <vector>

namespace Engine::Gfx {
class PostProcess {
   public:
    static constexpr VkFormat kHdrFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
    static constexpr std::uint32_t kMaxBloomLevels = 6;

    struct CompositeParams {
        std::uint32_t debugView = 0;
        bool manualSrgb = false;
        float timeSeconds = 0.0f;
        bool bloom = true;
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

    void beginScene(VkCommandBuffer cmd, const VkClearColorValue& clearColor);
    void endScene(VkCommandBuffer cmd);
    void recordBloom(VkCommandBuffer cmd);
    void beginComposite(VkCommandBuffer cmd, const Frame& frame, const CompositeParams& params);
    void endComposite(VkCommandBuffer cmd, const Frame& frame);

   private:
    struct BloomLevel {
        Image image;
        VkExtent2D extent{};
    };

    void createTargets();
    void writeDescriptors();
    void barrierToSampled(VkCommandBuffer cmd, VkImage image) const;

    VulkanContext& context;
    GraphicsSettings settings;
    float renderScale_ = 1.0f;
    VkSampleCountFlagBits sampleCount = VK_SAMPLE_COUNT_1_BIT;
    VkExtent2D windowSize{};
    VkExtent2D sceneSize{};

    Image depth;
    Image msaaColor;
    Image resolved;
    std::vector<BloomLevel> bloomLevels;
    std::vector<VkImageMemoryBarrier2> bloomBarriers;

    UniqueSampler sampler;
    UniqueDescriptorSetLayout setLayout;
    UniqueDescriptorPool descriptorPool;
    std::vector<VkDescriptorSet> downSets;
    std::vector<VkDescriptorSet> upSets;
    VkDescriptorSet compositeSet{};
    VkDescriptorSet compositePlainSet{};
    UniquePipelineLayout layout;
    UniquePipeline downPipeline;
    UniquePipeline upPipeline;
    UniquePipeline compositePipeline;
};
}
