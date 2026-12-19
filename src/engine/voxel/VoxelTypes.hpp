#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Engine::Voxel {

using BlockId = std::uint16_t;
inline constexpr BlockId Air = 0;

inline constexpr int ChunkSize = 16;
inline constexpr int ChunkBlockCount = ChunkSize * ChunkSize * ChunkSize;

// Overworld bounds: a 59,999,968-block square border and 384 vertical blocks.
// Rendering uses a camera-relative origin to keep sub-block precision far out.
inline constexpr int WorldBorderBlocks = 29'999'984;
inline constexpr int WorldMinY = -64;
inline constexpr int WorldMaxY = 319;
inline constexpr int WorldMinChunkY = -4;
inline constexpr int WorldMaxChunkY = 19;

// Terrain starts at the bottom of the world and goes up as far as each column needs; sections
// above that are created when something is placed in them.
inline constexpr int TerrainMinChunkY = WorldMinChunkY;

inline constexpr int DefaultViewDistanceChunks = 6;

struct Int3 {
    int x = 0;
    int y = 0;
    int z = 0;

    friend constexpr bool operator==(const Int3&, const Int3&) = default;
};

struct Int3Hash {
    std::size_t operator()(const Int3& value) const noexcept
    {
        // SplitMix64 finaliser per axis; negative coordinates wrap to uint32.
        const auto mix = [](std::uint64_t x) {
            x += 0x9e3779b97f4a7c15ull;
            x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
            x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
            return x ^ (x >> 31);
        };
        const std::uint64_t x = mix(static_cast<std::uint32_t>(value.x));
        const std::uint64_t y = mix(static_cast<std::uint32_t>(value.y));
        const std::uint64_t z = mix(static_cast<std::uint32_t>(value.z));
        return static_cast<std::size_t>(x ^ (y << 1) ^ (z >> 1));
    }
};

// True if the block position is inside the world border and between the bottom and the top of the world.
constexpr bool isInsideWorld(int x, int y, int z) noexcept
{
    return x >= -WorldBorderBlocks && x <= WorldBorderBlocks && z >= -WorldBorderBlocks && z <= WorldBorderBlocks && y >= WorldMinY &&
           y <= WorldMaxY;
}

constexpr int floorDiv(int value, int divisor)
{
    const int quotient = value / divisor;
    return value % divisor < 0 ? quotient - 1 : quotient;
}

constexpr int floorMod(int value, int divisor)
{
    const int remainder = value % divisor;
    return remainder < 0 ? remainder + divisor : remainder;
}

struct Float2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct Float3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// Water deeper than this is as deep as the shader needs to know.
inline constexpr int kWaterDepthCap = 8;

// A solid face that stands in water carries 1 plus the blocks of water above it, up to this many: the sun
// is gone below a few blocks of water, so the shader has no use for more.
inline constexpr int kSubmergedCap = 4;

// Chunk-local mesh vertex. The renderer uploads this layout unchanged.
struct VoxelVertex {
    Float3 position{};
    Float3 normal{ 0.0f, 1.0f, 0.0f };
    Float2 uv{};  // In block units, so the texture repeats across merged quads.
    std::uint32_t textureTile = 0;
    float ambientOcclusion = 1.0f;
    // Smooth light of the corner, 0 to 255 for light level 0 to 15. Sky light is
    // scaled by the time of day in the shader; block light is not.
    std::uint8_t skyLight = 255;
    std::uint8_t blockLight = 0;
    // Water faces: how many blocks of water lie below the corner, 0 at the shore to kWaterDepthCap. The water
    // shader tints and fades the surface by it. Solid faces: 0 when dry; when the face stands in water, 1 plus
    // the blocks of water above it (to kSubmergedCap), so that the shader can light the bed with caustics.
    std::uint8_t waterDepth = 0;
    // Which corner of its quad the vertex is, in the two axes along the face: bit 0 is set on the far side
    // along the first axis, bit 1 along the second (the axes after the normal's, see emitQuad). The vertex
    // shader grows solid quads by a hair on these sides so that no gap opens between neighbouring quads.
    std::uint8_t corner = 0;
};
static_assert(sizeof(VoxelVertex) == 44, "Update Pipelines.cpp when the vertex layout changes.");

// Water shares the vertex array with the solid faces but has its own indices,
// because it is drawn afterwards and with blending.
struct VoxelMeshData {
    std::vector<VoxelVertex> vertices;
    std::vector<std::uint32_t> indices;       // Opaque and cutout faces.
    std::vector<std::uint32_t> waterIndices;  // Translucent faces.

    bool empty() const noexcept { return indices.empty() && waterIndices.empty(); }
    std::size_t triangleCount() const noexcept { return (indices.size() + waterIndices.size()) / 3; }
};

}  // namespace Engine::Voxel
