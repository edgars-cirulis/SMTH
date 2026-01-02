#pragma once

#include "Resources.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"

namespace Engine::Gfx {
class NoiseTexture {
   public:
    static constexpr std::uint32_t kSize = 128;

    NoiseTexture(VulkanContext& context, Uploader& uploader);

    VkImageView view() const noexcept { return image.view(); }
    VkSampler sampler() const noexcept { return textureSampler.get(); }

    static float cell(int x, int y, int z) noexcept;

   private:
    Image image;
    UniqueSampler textureSampler;
};
}
