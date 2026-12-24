#pragma once

#include "Resources.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"
#include "engine/render/InterfaceAssets.hpp"

namespace Engine::Gfx {
class InterfaceTextures {
   public:
    InterfaceTextures(VulkanContext& context, Uploader& uploader, const Render::Font& font, VkDescriptorImageInfo surfaces);

    VkDescriptorSetLayout setLayout() const noexcept { return layout.get(); }
    VkDescriptorSet set() const noexcept { return descriptor; }

   private:
    Image letters;
    UniqueSampler sampler;
    UniqueDescriptorSetLayout layout;
    UniqueDescriptorPool pool;
    VkDescriptorSet descriptor{};
};
}
