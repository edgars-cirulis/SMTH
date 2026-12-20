#pragma once

#include "Resources.hpp"
#include "VulkanContext.hpp"

namespace Engine::Gfx {
class MaterialBuffer {
   public:
    explicit MaterialBuffer(VulkanContext& context);

    VkDescriptorSetLayout setLayout() const noexcept { return layout.get(); }
    VkDescriptorSet set() const noexcept { return descriptor; }

   private:
    Buffer buffer;
    UniqueDescriptorSetLayout layout;
    UniqueDescriptorPool pool;
    VkDescriptorSet descriptor{};
};
}
