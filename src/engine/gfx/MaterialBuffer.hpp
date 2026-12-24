#pragma once

#include "Resources.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"

namespace Engine::Gfx {
class MaterialBuffer {
   public:
    MaterialBuffer(VulkanContext& context, Uploader& uploader);

    VkDescriptorSetLayout setLayout() const noexcept { return layout.get(); }
    VkDescriptorSet set() const noexcept { return descriptor; }

   private:
    Buffer buffer;
    UniqueDescriptorSetLayout layout;
    UniqueDescriptorPool pool;
    VkDescriptorSet descriptor{};
};
}
