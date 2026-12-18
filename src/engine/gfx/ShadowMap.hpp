#pragma once

#include "Resources.hpp"
#include "VulkanContext.hpp"
#include "engine/render/ShadowCascades.hpp"

#include <array>
#include <cstdint>
#include <functional>

namespace Engine::Gfx {

// The cascaded sun shadow map: one D32 array layer per cascade.
class ShadowMap {
   public:
    ShadowMap(VulkanContext& context, std::uint32_t resolution);

    // Edge of each cascade, in texels.
    std::uint32_t resolution() const noexcept { return size; }

    // Compares a reference depth with the map: 1 where the reference is in front of the stored depth.
    VkSampler sampler() const noexcept { return comparisonSampler.get(); }
    // All layers, for sampling.
    VkImageView view() const noexcept { return image.view(); }

    // Renders every cascade through drawCasters and leaves the map ready for
    // fragment shader reads.
    void render(VkCommandBuffer cmd, const std::function<void(std::uint32_t cascade)>& drawCasters);

   private:
    VulkanContext& context;
    std::uint32_t size;
    Image image;
    std::array<UniqueImageView, Render::kShadowCascadeCount> layerViews;
    UniqueSampler comparisonSampler;
};

}  // namespace Engine::Gfx
