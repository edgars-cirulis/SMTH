#pragma once

#include "Resources.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"

namespace Engine::Gfx {
class MaterialLibrary {
   public:
    MaterialLibrary(VulkanContext& context, Uploader& uploader);

    VkDescriptorSetLayout setLayout() const noexcept { return layout.get(); }
    VkDescriptorSet set() const noexcept { return descriptor; }
    VkDescriptorImageInfo colorTexture() const noexcept
    {
        return { colorSampler.get(), colors.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    }

   private:
    void createLayout();
    void uploadTable(Uploader& uploader);
    void bakeSurfaces(Uploader& uploader);
    void bakeDetails(Uploader& uploader);
    UniqueSampler createSampler(float anisotropy) const;
    void writeTextures();

    VulkanContext& context;
    Buffer table;
    Image colors;
    Image finishes;
    Image details;
    UniqueSampler colorSampler;
    UniqueSampler finishSampler;
    UniqueSampler detailSampler;
    UniqueDescriptorSetLayout layout;
    UniqueDescriptorPool pool;
    VkDescriptorSet descriptor{};
};
}
