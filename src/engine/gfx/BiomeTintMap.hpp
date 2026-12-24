#pragma once

#include "Resources.hpp"
#include "VulkanContext.hpp"
#include "engine/voxel/BiomeTintField.hpp"

#include <array>

namespace Engine::Gfx {
class BiomeTintMap {
   public:
    explicit BiomeTintMap(VulkanContext& context);

    VkImageView view() const noexcept { return image.view(); }
    VkSampler sampler() const noexcept { return textureSampler.get(); }

    void reset() { field = {}; }
    void update(VkCommandBuffer cmd, std::uint32_t slot, const Voxel::TerrainModel& terrain, double worldX, double worldZ);

   private:
    VulkanContext& context;
    Image image;
    UniqueSampler textureSampler;
    std::array<Buffer, kFramesInFlight> staging;
    Voxel::BiomeTintField field;
    bool uploaded = false;
};
}
