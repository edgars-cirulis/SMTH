#include "BiomeTintField.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Engine::Voxel {
namespace {
constexpr int kSlackTexels = 2;
constexpr int kJumpTexels = 32;

std::size_t cellOf(int texelX, int texelZ) noexcept
{
    return static_cast<std::size_t>(floorMod(texelZ, BiomeTintField::kSize)) * BiomeTintField::kSize +
           static_cast<std::size_t>(floorMod(texelX, BiomeTintField::kSize));
}

int stepTowards(int offset) noexcept
{
    return std::abs(offset) <= kSlackTexels ? 0 : (offset > 0 ? 1 : -1);
}

template <typename Add>
void addWrapped(int first, int count, Add&& add)
{
    const int start = floorMod(first, BiomeTintField::kSize);
    const int head = std::min(count, BiomeTintField::kSize - start);
    add(start, head);
    if (count > head)
        add(0, count - head);
}
}

BiomeTintField::BiomeTintField()
{
    for (std::vector<Factor>& layer : texels)
        layer.assign(static_cast<std::size_t>(kSize) * kSize, Factor{ 1.0f, 1.0f, 1.0f });
}

void BiomeTintField::fill(const TerrainModel& terrain, int fromX, int toX, int fromZ, int toZ)
{
    for (int z = fromZ; z < toZ; ++z) {
        for (int x = fromX; x < toX; ++x) {
            const BiomeTint tint = cellTint(terrain, x * kBlocksPerTexel, z * kBlocksPerTexel);
            texels[0][cellOf(x, z)] = tint.vegetation;
            texels[1][cellOf(x, z)] = tint.water;
        }
    }
}

std::vector<BiomeTintField::Region> BiomeTintField::follow(const TerrainModel& terrain, double worldX, double worldZ)
{
    const int wantedX = static_cast<int>(std::floor(worldX / kBlocksPerTexel)) - kSize / 2;
    const int wantedZ = static_cast<int>(std::floor(worldZ / kBlocksPerTexel)) - kSize / 2;
    if (!filled || std::abs(wantedX - originX) > kJumpTexels || std::abs(wantedZ - originZ) > kJumpTexels) {
        filled = true;
        originX = wantedX;
        originZ = wantedZ;
        fill(terrain, originX, originX + kSize, originZ, originZ + kSize);
        return { { 0, 0, kSize, kSize } };
    }

    std::vector<Region> changed;
    if (const int step = stepTowards(wantedX - originX); step != 0) {
        const int column = step > 0 ? originX + kSize : originX - 1;
        originX += step;
        fill(terrain, column, column + 1, originZ, originZ + kSize);
        addWrapped(column - 1, 3, [&](int first, int count) { changed.push_back({ first, 0, count, kSize }); });
    }
    if (const int step = stepTowards(wantedZ - originZ); step != 0) {
        const int row = step > 0 ? originZ + kSize : originZ - 1;
        originZ += step;
        fill(terrain, originX, originX + kSize, row, row + 1);
        addWrapped(row - 1, 3, [&](int first, int count) { changed.push_back({ 0, first, kSize, count }); });
    }
    return changed;
}

void BiomeTintField::pack(std::span<std::byte, kImageBytes> image, const Region& region) const
{
    for (int layer = 0; layer < kLayers; ++layer) {
        const std::vector<Factor>& source = texels[static_cast<std::size_t>(layer)];
        for (int z = region.z; z < region.z + region.depth; ++z) {
            std::byte* out = image.data() + offsetOf(layer, region.x, z);
            for (int x = region.x; x < region.x + region.width; ++x) {
                Factor sum{ 0.0f, 0.0f, 0.0f };
                for (int dz = -1; dz <= 1; ++dz)
                    for (int dx = -1; dx <= 1; ++dx)
                        for (std::size_t c = 0; c < sum.size(); ++c)
                            sum[c] += source[cellOf(x + dx, z + dz)][c];
                for (const float value : sum)
                    *out++ = static_cast<std::byte>(std::lround(std::clamp(value / 9.0f / kTintScale, 0.0f, 1.0f) * 255.0f));
                *out++ = std::byte{ 255 };
            }
        }
    }
}
}
