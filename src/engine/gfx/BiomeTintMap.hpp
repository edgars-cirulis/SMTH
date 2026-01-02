#pragma once

#include "Resources.hpp"
#include "VulkanContext.hpp"
#include "engine/voxel/BiomeColors.hpp"

#include <array>
#include <vector>

namespace Engine::Gfx {
class BiomeTintMap {
   public:
    static constexpr std::uint32_t kSize = 256;
    static constexpr int kBlocksPerTexel = 4;
    static constexpr std::uint32_t kLayers = 2;

    explicit BiomeTintMap(VulkanContext& context);

    VkImageView view() const noexcept { return image.view(); }
    VkSampler sampler() const noexcept { return textureSampler.get(); }

    void update(VkCommandBuffer cmd, std::uint32_t slot, const Voxel::TerrainModel& terrain, double worldX, double worldZ);

   private:
    using Factor = std::array<float, 3>;

    void fill(const Voxel::TerrainModel& terrain, int newOriginX, int newOriginZ);
    void pack(std::byte* destination) const;

    VulkanContext& context;
    Image image;
    UniqueSampler textureSampler;
    std::array<Buffer, kFramesInFlight> staging;
    std::array<std::vector<Factor>, kLayers> texels;
    bool filled = false;
    int originX = 0;
    int originZ = 0;
};
}
