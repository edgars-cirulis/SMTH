#pragma once

#include "Resources.hpp"
#include "VulkanContext.hpp"
#include "engine/render/ShadowCascades.hpp"

#include <array>
#include <cstdint>
#include <functional>

namespace Engine::Gfx {
class ShadowMap {
   public:
    ShadowMap(VulkanContext& context, std::uint32_t resolution);

    std::uint32_t resolution() const noexcept { return size; }

    VkSampler sampler() const noexcept { return comparisonSampler.get(); }
    VkImageView view() const noexcept { return image.view(); }

    void render(VkCommandBuffer cmd, std::uint32_t redraw, const std::function<void(std::uint32_t cascade)>& drawCasters);

   private:
    VulkanContext& context;
    std::uint32_t size;
    Image image;
    std::array<UniqueImageView, Render::kShadowCascadeCount> layerViews;
    UniqueSampler comparisonSampler;
    std::uint32_t drawn = 0;
};
}
