#pragma once

#include "VoxelTypes.hpp"

#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace Engine::Voxel {

// What the GPU reads: 8 bytes instead of the 44 of VoxelVertex. Mesh vertices
// sit on whole block corners of a 16 block chunk, but for the surface of water,
// which is lowered in sixteenths of a block, and their normals follow an axis, so
// almost everything fits in a few bits.
//
//   geometry: bits  0..4   x   chunk-local, 0 to 16
//                   5..9   y   whole blocks
//                  10..14  z
//                  15..16  axis of the normal (0 x, 1 y, 2 z)
//                  17      1 if the normal points down its axis
//                  18..25  texture tile (8 bits; supports up to 256 atlas entries)
//                  26..29  y, sixteenths of a block more (the surface of water is lower than its block)
//                  30..31  corner of the quad along the two axes of the face (see VoxelVertex::corner)
//   shading:  bits  0..7   sky light      0 to 255
//                   8..15  block light
//                  16..23  corner occlusion, 255 is fully open
//                  24..31  water depth in blocks (water faces only, otherwise 0)
//
// The texture coordinate is not stored: it is the position along the two other
// axes (see unpackUv). Texture tiles repeat every block, so this differs from
// the mesher's coordinate only by a whole number of blocks.
// Keep in sync with the unpacking in shaders/mesh.vert, water.vert and shadow.vert.
struct PackedVoxelVertex {
    std::uint32_t geometry = 0;
    std::uint32_t shading = 0;
};
static_assert(sizeof(PackedVoxelVertex) == 8, "Update Pipelines.cpp when the vertex layout changes.");

inline constexpr int kPackedMaxCoordinate = 31;
inline constexpr std::uint32_t kPackedMaxTile = 255;

// Throws std::logic_error for a vertex that does not fit (off the block grid, a
// slanted normal, a tile that is too high). The mesher never makes one. Heights go in sixteenths of a block.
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

    // Whole blocks and sixteenths of a block for the height.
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

// The inverse of packVertex, as the shaders do it. uv is the texture coordinate
// derived from the position.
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
    // u runs along the tangent and v against the bitangent of mesh.vert, so that a tile looks upright
    // and unmirrored from outside, and a normal map made with green up lights correctly. The atlas rows
    // run downwards. X faces run along z and y, Y faces along z and x, Z faces along x and y.
    vertex.uv = axis == 0   ? Float2{ -sign * vertex.position.z, -vertex.position.y }
                : axis == 1 ? Float2{ sign * vertex.position.z, -vertex.position.x }
                            : Float2{ sign * vertex.position.x, -vertex.position.y };
    return vertex;
}

}  // namespace Engine::Voxel
