#pragma once

#include "Blocks.hpp"
#include "VoxelTypes.hpp"

#include <array>

namespace Engine::Voxel {

inline constexpr int MaxLight = 15;
// Light is stored per block in one byte: block light in the high nibble, sky light
// in the low one. A section that was never lit counts as open sky.
inline constexpr std::uint8_t kFullSkyLight = MaxLight;

constexpr std::uint8_t packLight(int sky, int block) noexcept
{
    return static_cast<std::uint8_t>((block << 4) | sky);
}
constexpr int skyLightOf(std::uint8_t light) noexcept
{
    return light & 0x0F;
}
constexpr int blockLightOf(std::uint8_t light) noexcept
{
    return light >> 4;
}

// A 16^3 block section. Coordinates passed to get/set are chunk-local.
class VoxelChunk {
   public:
    VoxelChunk() { lightValues.fill(kFullSkyLight); }

    // Position of a chunk-local block in data() and lightData().
    static constexpr std::size_t indexOf(int x, int y, int z) noexcept { return index(x, y, z); }

    BlockId get(int x, int y, int z) const noexcept { return inside(x, y, z) ? blocks[index(x, y, z)] : Air; }

    // Returns true if the block changed.
    bool set(int x, int y, int z, BlockId id) noexcept
    {
        if (!inside(x, y, z))
            return false;
        BlockId& target = blocks[index(x, y, z)];
        if (target == id)
            return false;
        nonAir += (id != Air) - (target != Air);
        lightProof += static_cast<int>(stopsLight(id)) - static_cast<int>(stopsLight(target));
        target = id;
        markMeshDirty();
        return true;
    }

    // Replaces every block at once, from ChunkBlockCount blocks in the order of data().
    void assignBlocks(const BlockId* source) noexcept
    {
        int count = 0;
        int proof = 0;
        for (std::size_t i = 0; i < blocks.size(); ++i) {
            blocks[i] = source[i];
            count += source[i] != Air;
            proof += stopsLight(source[i]);
        }
        nonAir = count;
        lightProof = proof;
        markMeshDirty();
    }

    bool dirtyMesh() const noexcept { return dirty; }
    void clearDirty() noexcept { dirty = false; }
    void markMeshDirty() noexcept
    {
        dirty = true;
        ++revision;
    }
    std::uint64_t meshRevision() const noexcept { return revision; }

    // Packed sky and block light. Written by the lighting pass, not by set().
    std::uint8_t light(int x, int y, int z) const noexcept { return inside(x, y, z) ? lightValues[index(x, y, z)] : kFullSkyLight; }
    const std::array<std::uint8_t, ChunkBlockCount>& lightData() const noexcept { return lightValues; }
    std::array<std::uint8_t, ChunkBlockCount>& lightStorage() noexcept { return lightValues; }

    const std::array<BlockId, ChunkBlockCount>& data() const noexcept { return blocks; }
    std::size_t nonAirCount() const noexcept { return static_cast<std::size_t>(nonAir); }
    // True if every block stops all light and none gives any off, as in the rock below the ground. The
    // light of such a section is zero everywhere and needs no work.
    bool isLightProof() const noexcept { return lightProof == static_cast<int>(ChunkBlockCount); }

   private:
    static constexpr bool stopsLight(BlockId id) noexcept
    {
        const BlockDefinition& definition = blockDefinition(id);
        return definition.lightOpacity >= MaxLight && definition.lightEmission == 0;
    }
    static constexpr bool inside(int x, int y, int z) noexcept
    {
        return x >= 0 && x < ChunkSize && y >= 0 && y < ChunkSize && z >= 0 && z < ChunkSize;
    }
    static constexpr std::size_t index(int x, int y, int z) noexcept
    {
        return static_cast<std::size_t>(x + ChunkSize * (z + ChunkSize * y));
    }

    std::array<BlockId, ChunkBlockCount> blocks{};
    std::array<std::uint8_t, ChunkBlockCount> lightValues{};
    std::uint64_t revision = 1;
    int nonAir = 0;
    int lightProof = 0;  // The blocks that stop all light and give none off.
    bool dirty = true;
};

}  // namespace Engine::Voxel
