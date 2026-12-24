#pragma once

#include "BiomeColors.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace Engine::Voxel {
class BiomeTintField {
   public:
    static constexpr int kSize = 256;
    static constexpr int kBlocksPerTexel = 4;
    static constexpr int kLayers = 2;
    static constexpr std::size_t kTexelBytes = 4;
    static constexpr std::size_t kImageBytes = static_cast<std::size_t>(kSize) * kSize * kLayers * kTexelBytes;

    struct Region {
        int x = 0;
        int z = 0;
        int width = 0;
        int depth = 0;
    };

    BiomeTintField();

    std::vector<Region> follow(const TerrainModel& terrain, double worldX, double worldZ);
    void pack(std::span<std::byte, kImageBytes> image, const Region& region) const;

    static constexpr std::size_t offsetOf(int layer, int x, int z) noexcept
    {
        return (static_cast<std::size_t>(layer * kSize + z) * kSize + static_cast<std::size_t>(x)) * kTexelBytes;
    }

   private:
    using Factor = std::array<float, 3>;

    void fill(const TerrainModel& terrain, int fromX, int toX, int fromZ, int toZ);

    std::array<std::vector<Factor>, kLayers> texels;
    bool filled = false;
    int originX = 0;
    int originZ = 0;
};
}
