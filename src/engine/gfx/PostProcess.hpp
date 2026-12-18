#pragma once

#include "Pipelines.hpp"
#include "Resources.hpp"
#include "VulkanContext.hpp"
#include "engine/core/Settings.hpp"

#include <cstdint>
#include <vector>

namespace Engine::Gfx {

// The scene is drawn as linear HDR colour into a 16-bit float target. After it come
// a bloom chain and one composite pass that tone maps, adds the bloom and a vignette
// and writes the swapchain image. This class owns those targets and the passes after
// the scene; Renderer draws the scene itself between beginScene() and endScene(), and
// the overlay between beginComposite() and endComposite().
class PostProcess {
   public:
    static constexpr VkFormat kHdrFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
    // The number of images in the bloom chain, at most; fewer for small windows.
    static constexpr std::uint32_t kMaxBloomLevels = 6;

    struct CompositeParams {
        std::uint32_t debugView = 0;
        bool manualSrgb = false;  // The swapchain is UNORM: encode sRGB in the shader.
        float timeSeconds = 0.0f;
        bool bloom = true;
    };

    PostProcess(VulkanContext& context, const GraphicsSettings& settings);

    PostProcess(const PostProcess&) = delete;
    PostProcess& operator=(const PostProcess&) = delete;

    // Creates the targets for the size of the swapchain. The GPU must be idle.
    void resize();
    // Rebuilds the pipelines that write the swapchain, after its format changed.
    void rebuildPipelines();

    // The size of the window, as the targets were made for it.
    VkExtent2D windowExtent() const noexcept { return windowSize; }
    // The 3D scene is drawn at this size: the window times render_scale.
    VkExtent2D sceneExtent() const noexcept { return sceneSize; }
    VkSampleCountFlagBits samples() const noexcept { return sampleCount; }
    bool bloomEnabled() const noexcept { return settings.bloom && settings.bloomStrength > 0.0f && !bloomLevels.empty(); }

    // Starts the scene pass: the HDR colour target (cleared) and depth (cleared). Sets the
    // viewport and scissor to the scene size.
    void beginScene(VkCommandBuffer cmd, const VkClearColorValue& clearColor);
    // Ends the scene pass and resolves the samples.
    void endScene(VkCommandBuffer cmd);
    // Blurs the bright parts of the resolved scene into the bloom chain.
    void recordBloom(VkCommandBuffer cmd);
    // Starts the pass that writes the swapchain image and draws the final picture into it.
    // Overlay geometry can be drawn after this; finish with endComposite().
    void beginComposite(VkCommandBuffer cmd, const Frame& frame, const CompositeParams& params);
    // Ends that pass and hands the image to the presentation engine.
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
    VkSampleCountFlagBits sampleCount = VK_SAMPLE_COUNT_1_BIT;
    VkExtent2D windowSize{};
    VkExtent2D sceneSize{};

    Image depth;
    Image msaaColor;  // Empty without multisampling.
    Image resolved;   // What the scene pass leaves, with one sample per pixel.
    std::vector<BloomLevel> bloomLevels;
    std::vector<VkImageMemoryBarrier2> bloomBarriers;  // Reused every frame.

    UniqueSampler sampler;
    UniqueDescriptorSetLayout setLayout;
    UniqueDescriptorPool descriptorPool;
    std::vector<VkDescriptorSet> downSets;  // downSets[i] reads what level i is made from.
    std::vector<VkDescriptorSet> upSets;    // upSets[i] reads level i + 1.
    VkDescriptorSet compositeSet{};         // The scene and bloom level 0.
    VkDescriptorSet compositePlainSet{};    // The scene twice: nothing to add.
    UniquePipelineLayout layout;
    UniquePipeline downPipeline;
    UniquePipeline upPipeline;
    UniquePipeline compositePipeline;
};

}  // namespace Engine::Gfx
