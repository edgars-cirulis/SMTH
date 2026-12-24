#pragma once

#include "Resources.hpp"
#include "VulkanContext.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/PrecipitationCeiling.hpp"

#include <array>

namespace Engine::Gfx {
class PrecipitationMap {
   public:
    explicit PrecipitationMap(VulkanContext& context);

    VkImageView view() const noexcept { return image.view(); }
    VkSampler sampler() const noexcept { return textureSampler.get(); }

    void reset()
    {
        ceiling = {};
        uploaded = false;
    }
    void update(VkCommandBuffer cmd, std::uint32_t slot, const Voxel::ChunkManager& world, double x, double y, double z, bool active);

   private:
    static constexpr int kColumnsPerFrame = 160;

    VulkanContext& context;
    Image image;
    UniqueSampler textureSampler;
    std::array<Buffer, kFramesInFlight> staging;
    Voxel::PrecipitationCeiling ceiling;
    bool uploaded = false;
};
}
