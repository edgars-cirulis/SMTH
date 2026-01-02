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

inline PackedVoxelVertex packVertex(const VoxelVertex& vertex)
{
    const auto coordinate = [](float value) {
        const float rounded = std::round(value);
        if (rounded != value || rounded < 0.0f || rounded > float(kPackedMaxCoordinate))
            throw std::logic_error("Mesh vertex is off the chunk grid");
        return static_cast<std::uint32_t>(rounded);
    };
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
    const float occlusion = std::round(vertex.ambientOcclusion * 255.0f);
    if (occlusion < 0.0f || occlusion > 255.0f || std::abs(occlusion / 255.0f - vertex.ambientOcclusion) > 1.0e-4f)
        throw std::logic_error("Corner occlusion is not a multiple of 1/255");

    const float sixteenths = vertex.position.y * 16.0f;
    const float roundedHeight = std::round(sixteenths);
    if (roundedHeight != sixteenths || roundedHeight < 0.0f || roundedHeight > float(kPackedMaxCoordinate * 16 + 15))
        throw std::logic_error("Mesh vertex is off the chunk grid");
    const auto height = static_cast<std::uint32_t>(roundedHeight);

    if (vertex.corner > 3)
        throw std::logic_error("Quad corner does not fit a packed vertex");

    PackedVoxelVertex packed;
    packed.geometry = coordinate(vertex.position.x) | ((height >> 4) << 5) | (coordinate(vertex.position.z) << 10) |
                      (static_cast<std::uint32_t>(axis) << 15) | ((normal[axis] < 0.0f ? 1u : 0u) << 17) | (vertex.textureTile << 18) |
                      ((height & 15u) << 26) | (std::uint32_t(vertex.corner) << 30);
    packed.shading = std::uint32_t(vertex.skyLight) | (std::uint32_t(vertex.blockLight) << 8) |
                     (static_cast<std::uint32_t>(occlusion) << 16) | (std::uint32_t(vertex.waterDepth) << 24);
    return packed;
}

inline VoxelVertex unpackVertex(const PackedVoxelVertex& packed)
{
    VoxelVertex vertex;
    vertex.position = { float(packed.geometry & 31u), float((packed.geometry >> 5) & 31u) + float((packed.geometry >> 26) & 15u) / 16.0f,
                        float((packed.geometry >> 10) & 31u) };
    const std::uint32_t axis = (packed.geometry >> 15) & 3u;
    const float sign = ((packed.geometry >> 17) & 1u) ? -1.0f : 1.0f;
    vertex.normal = { axis == 0 ? sign : 0.0f, axis == 1 ? sign : 0.0f, axis == 2 ? sign : 0.0f };
    vertex.textureTile = (packed.geometry >> 18) & 255u;
    vertex.corner = static_cast<std::uint8_t>(packed.geometry >> 30);
    vertex.skyLight = static_cast<std::uint8_t>(packed.shading & 255u);
    vertex.blockLight = static_cast<std::uint8_t>((packed.shading >> 8) & 255u);
    vertex.ambientOcclusion = float((packed.shading >> 16) & 255u) / 255.0f;
    vertex.waterDepth = static_cast<std::uint8_t>((packed.shading >> 24) & 255u);
    vertex.uv = axis == 0   ? Float2{ -sign * vertex.position.z, -vertex.position.y }
                : axis == 1 ? Float2{ sign * vertex.position.z, -vertex.position.x }
                            : Float2{ sign * vertex.position.x, -vertex.position.y };
    if (vertex.textureTile >= kFirstPlantTile && vertex.textureTile <= kLastPlantTile)
        vertex.uv = { float(vertex.corner & 1u), -float((vertex.corner >> 1) & 1u) };
    return vertex;
}
}
