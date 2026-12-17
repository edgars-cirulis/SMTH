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
    static constexpr std::uint32_t kResolution = 2048;

    explicit ShadowMap(VulkanContext& context);

    VkSampler sampler() const noexcept { return nearestSampler.get(); }
    // All layers, for sampling.
    VkImageView view() const noexcept { return image.view(); }

    // Renders every cascade through drawCasters and leaves the map ready for
    // fragment shader reads.
    void render(VkCommandBuffer cmd, const std::function<void(std::uint32_t cascade)>& drawCasters);

   private:
    VulkanContext& context;
    Image image;
    std::array<UniqueImageView, Render::kShadowCascadeCount> layerViews;
    UniqueSampler nearestSampler;
};

}  // namespace Engine::Gfx
