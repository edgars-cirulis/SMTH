#pragma once

#include "Resources.hpp"
#include "VulkanContext.hpp"

namespace Engine::Gfx {
class SkyMaps {
   public:
    explicit SkyMaps(VulkanContext& context);

    void createPipelines(VkDescriptorSetLayout frameSet);
    void record(VkCommandBuffer cmd, VkDescriptorSet frameSet);

    VkImageView reflectionView() const noexcept { return reflection.view(); }
    VkImageView cloudShadeView() const noexcept { return cloudShade.view(); }
    VkSampler sampler() const noexcept { return textureSampler.get(); }

   private:
    void draw(VkCommandBuffer cmd, VkPipeline pipeline, VkDescriptorSet frameSet, VkImageView target);
    void blurReflection(VkCommandBuffer cmd);

    VulkanContext& context;
    Image reflection;
    Image cloudShade;
    UniqueImageView reflectionTop;
    UniqueSampler textureSampler;
    UniquePipelineLayout layout;
    UniquePipeline reflectionPipeline;
    UniquePipeline cloudShadePipeline;
};
}
