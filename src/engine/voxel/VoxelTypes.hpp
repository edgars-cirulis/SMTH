#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Engine::Voxel {
using BlockId = std::uint16_t;
inline constexpr BlockId Air = 0;

inline constexpr int ChunkSize = 16;
inline constexpr int ChunkBlockCount = ChunkSize * ChunkSize * ChunkSize;

inline constexpr int WorldBorderBlocks = 29'999'984;
inline constexpr int WorldMinY = -64;
inline constexpr int WorldMaxY = 319;
inline constexpr int WorldMinChunkY = -4;
inline constexpr int WorldMaxChunkY = 19;

inline constexpr int TerrainMinChunkY = WorldMinChunkY;

struct Int3 {
    int x = 0;
    int y = 0;
    int z = 0;

    friend constexpr bool operator==(const Int3&, const Int3&) = default;
};

struct PlacedBlock {
    Int3 cell;
    BlockId id = Air;
};

struct BlockChange {
    Int3 cell;
    BlockId before = Air;
    BlockId after = Air;
};

struct Int3Hash {
    std::size_t operator()(const Int3& value) const noexcept
    {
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

constexpr std::uint64_t columnKey(int x, int z) noexcept
{
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32u) | static_cast<std::uint32_t>(z);
}

struct ColumnPosition {
    int x = 0;
    int z = 0;
};

constexpr ColumnPosition columnAt(std::uint64_t key) noexcept
{
    return { static_cast<std::int32_t>(key >> 32u), static_cast<std::int32_t>(key & 0xffffffffu) };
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

inline constexpr std::array<std::uint8_t, 4> kAoLevels{ 255, 244, 228, 214 };

inline constexpr int kWaterDepthCap = 8;
inline constexpr int kShoreDepth = 3;

inline constexpr int kSubmergedCap = 4;

struct VoxelVertex {
    Float3 position{};
    Float3 normal{ 0.0f, 1.0f, 0.0f };
    Float2 uv{};
    std::uint32_t textureTile = 0;
    float ambientOcclusion = 1.0f;
    std::uint8_t skyLight = 255;
    std::uint8_t blockLight = 0;
    std::uint8_t waterDepth = 0;
    std::uint8_t corner = 0;
};
static_assert(sizeof(VoxelVertex) == 44, "Update Pipelines.cpp when the vertex layout changes.");

inline constexpr int kChunkFaces = 6;
inline constexpr int kFaceGroups = kChunkFaces + 2;
inline constexpr int kCutoutGroup = kChunkFaces;
inline constexpr int kPlantGroup = kChunkFaces + 1;
inline constexpr std::uint8_t kCutoutGroups = (1u << kCutoutGroup) | (1u << kPlantGroup);
inline constexpr std::uint8_t kSolidGroups = (1u << kChunkFaces) - 1u;

constexpr int faceOf(int axis, int sign) noexcept
{
    return axis * 2 + (sign > 0 ? 1 : 0);
}

using FaceConnectivity = std::uint16_t;
inline constexpr FaceConnectivity kAllFacesConnected = 0x7FFF;

struct LampSpot {
    Float3 position{};
    bool burning = true;
};

struct VoxelMeshData {
    std::vector<VoxelVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::array<std::uint32_t, kFaceGroups + 1> groupStart{};
    std::vector<std::uint32_t> waterIndices;
    std::vector<LampSpot> lamps;
    FaceConnectivity visibility = kAllFacesConnected;

    bool empty() const noexcept { return indices.empty() && waterIndices.empty(); }
    std::size_t triangleCount() const noexcept { return (indices.size() + waterIndices.size()) / 3; }
};
}
