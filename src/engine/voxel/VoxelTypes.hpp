#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Engine::Voxel {

using BlockId = std::uint16_t;
inline constexpr BlockId Air = 0;
inline constexpr int ChunkSize = 16;
inline constexpr int ChunkBlockCount = ChunkSize * ChunkSize * ChunkSize;

struct Int3 {
    int x = 0;
    int y = 0;
    int z = 0;

    friend constexpr bool operator==(const Int3&, const Int3&) = default;
};

struct Int3Hash {
    std::size_t operator()(const Int3& value) const noexcept
    {
        // SplitMix-style combination; signed coordinates are intentionally
        // converted to uint32_t so negative world coordinates remain stable.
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

struct Float2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct Float3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Float4 {
    float x = 1.0f;
    float y = 1.0f;
    float z = 1.0f;
    float w = 1.0f;
};

// A renderer-neutral vertex. The Vulkan adapter can convert this to the
// engine's existing Vertex layout without coupling the voxel core to Vulkan.
struct VoxelVertex {
    Float3 position{};
    Float3 normal{ 0.0f, 1.0f, 0.0f };
    Float2 uv{};
    Float4 color{};
    BlockId block = Air;
    std::uint8_t textureTile = 0;
    float ambientOcclusion = 1.0f;
};

struct VoxelMeshData {
    std::vector<VoxelVertex> vertices;
    std::vector<std::uint32_t> indices;

    bool empty() const noexcept { return indices.empty(); }
    std::size_t triangleCount() const noexcept { return indices.size() / 3; }
};

constexpr int floorDiv(int value, int divisor)
{
    const int quotient = value / divisor;
    const int remainder = value % divisor;
    return remainder < 0 ? quotient - 1 : quotient;
}

constexpr int floorMod(int value, int divisor)
{
    const int remainder = value % divisor;
    return remainder < 0 ? remainder + divisor : remainder;
}

}  // namespace Engine::Voxel
