#pragma once

#include "Blocks.hpp"
#include "VoxelTypes.hpp"

#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace Engine::Voxel {
struct PackedVoxelVertex {
    std::uint32_t geometry = 0;
    std::uint32_t shading = 0;
};
static_assert(sizeof(PackedVoxelVertex) == 8, "Update Pipelines.cpp when the vertex layout changes.");

inline constexpr int kPackedMaxCoordinate = 31;
inline constexpr std::uint32_t kPackedMaxTile = 255;
inline constexpr std::uint32_t kPackedMaxWaterDepth = 15;

namespace detail {
inline std::uint32_t packedSixteenths(float value)
{
    const float scaled = value * 16.0f;
    const float rounded = std::round(scaled);
    if (rounded != scaled || rounded < 0.0f || rounded > float(kPackedMaxCoordinate * 16 + 15))
        throw std::logic_error("Mesh vertex is off the chunk grid");
    return static_cast<std::uint32_t>(rounded);
}

inline std::uint32_t packedOcclusionIndex(float occlusion)
{
    const float byte = std::round(occlusion * 255.0f);
    for (std::size_t index = 0; index < kAoLevels.size(); ++index) {
        if (byte == float(kAoLevels[index]) && std::abs(byte / 255.0f - occlusion) <= 1.0e-4f)
            return static_cast<std::uint32_t>(index);
    }
    throw std::logic_error("Corner occlusion is not a mesher level");
}
}

inline PackedVoxelVertex packVertex(const VoxelVertex& vertex)
{
    const float normal[3] = { vertex.normal.x, vertex.normal.y, vertex.normal.z };
    int axis = -1;
    for (int i = 0; i < 3; ++i) {
        if (normal[i] == 0.0f)
            continue;
        if (axis >= 0 || (normal[i] != 1.0f && normal[i] != -1.0f))
            throw std::logic_error("Mesh normal is not axis aligned");
        axis = i;
    }
    if (axis < 0)
        throw std::logic_error("Mesh normal is zero");
    if (vertex.textureTile > kPackedMaxTile)
        throw std::logic_error("Texture tile does not fit a packed vertex");
    if (vertex.waterDepth > kPackedMaxWaterDepth)
        throw std::logic_error("Water depth does not fit a packed vertex");
    const std::uint32_t occlusion = detail::packedOcclusionIndex(vertex.ambientOcclusion);
    const std::uint32_t x = detail::packedSixteenths(vertex.position.x);
    const std::uint32_t y = detail::packedSixteenths(vertex.position.y);
    const std::uint32_t z = detail::packedSixteenths(vertex.position.z);
    if (vertex.corner > 3)
        throw std::logic_error("Quad corner does not fit a packed vertex");

    PackedVoxelVertex packed;
    packed.geometry = (x >> 4) | ((y >> 4) << 5) | ((z >> 4) << 10) | (static_cast<std::uint32_t>(axis) << 15) |
                      ((normal[axis] < 0.0f ? 1u : 0u) << 17) | (vertex.textureTile << 18) | ((y & 15u) << 26) |
                      (std::uint32_t(vertex.corner) << 30);
    packed.shading = std::uint32_t(vertex.skyLight) | (std::uint32_t(vertex.blockLight) << 8) | (occlusion << 16) |
                     (std::uint32_t(vertex.waterDepth) << 18) | ((x & 15u) << 22) | ((z & 15u) << 26);
    return packed;
}

inline VoxelVertex unpackVertex(const PackedVoxelVertex& packed)
{
    VoxelVertex vertex;
    vertex.position = { float(packed.geometry & 31u) + float((packed.shading >> 22) & 15u) / 16.0f,
                        float((packed.geometry >> 5) & 31u) + float((packed.geometry >> 26) & 15u) / 16.0f,
                        float((packed.geometry >> 10) & 31u) + float((packed.shading >> 26) & 15u) / 16.0f };
    const std::uint32_t axis = (packed.geometry >> 15) & 3u;
    const float sign = ((packed.geometry >> 17) & 1u) ? -1.0f : 1.0f;
    vertex.normal = { axis == 0 ? sign : 0.0f, axis == 1 ? sign : 0.0f, axis == 2 ? sign : 0.0f };
    vertex.textureTile = (packed.geometry >> 18) & 255u;
    vertex.corner = static_cast<std::uint8_t>(packed.geometry >> 30);
    vertex.skyLight = static_cast<std::uint8_t>(packed.shading & 255u);
    vertex.blockLight = static_cast<std::uint8_t>((packed.shading >> 8) & 255u);
    vertex.ambientOcclusion = float(kAoLevels[(packed.shading >> 16) & 3u]) / 255.0f;
    vertex.waterDepth = static_cast<std::uint8_t>((packed.shading >> 18) & 15u);
    vertex.uv = axis == 0   ? Float2{ -sign * vertex.position.z, -vertex.position.y }
                : axis == 1 ? Float2{ sign * vertex.position.z, -vertex.position.x }
                            : Float2{ sign * vertex.position.x, -vertex.position.y };
    if (vertex.textureTile >= kFirstPlantTile && vertex.textureTile <= kLastPlantTile)
        vertex.uv = { float(vertex.corner & 1u), -float((vertex.corner >> 1) & 1u) };
    return vertex;
}
}
