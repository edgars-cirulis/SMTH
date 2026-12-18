#pragma once

#include "Resources.hpp"
#include "TextureMipChain.hpp"
#include "TextureStreamingPolicy.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace Engine::Gfx {

// The block texture atlases (colour, normal, roughness/metal, occlusion) and the
// descriptor set that exposes them. Only the mip levels the nearest geometry
// needs are kept on the GPU.
class MaterialAtlas {
   public:
    static constexpr std::uint32_t kMapCount = 4;

    // Loads assets/textures/voxel_atlas_*.tga and records the initial upload.
    MaterialAtlas(VulkanContext& context, Uploader& uploader, const GraphicsSettings& settings);

    VkDescriptorSetLayout setLayout() const noexcept { return layout.get(); }
    VkDescriptorSet set() const noexcept { return descriptorSet; }
    std::uint32_t residentMip() const noexcept { return baseMip; }

    // Adjusts residency to the distance of the nearest geometry. A change waits
    // for the GPU, so call it before anything in the frame binds set().
    void stream(float nearestDistance, double timeSeconds);

   private:
    struct Map {
        VkFormat format = VK_FORMAT_UNDEFINED;
        std::vector<TextureMipLevel> mips;
        Image image;
    };

    // Replaces the GPU images with mip levels [mip, end) and points the set at them.
    void makeResident(std::uint32_t mip);

    VulkanContext& context;
    Uploader& uploader;
    std::array<Map, kMapCount> maps;
    UniqueSampler sampler;
    UniqueDescriptorSetLayout layout;
    UniqueDescriptorPool pool;
    VkDescriptorSet descriptorSet{};
    std::uint32_t baseMip = kInitialResidentMip;
    double lastChangeSeconds = -1000.0;
};

}  // namespace Engine::Gfx
