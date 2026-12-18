#include "GreedyMesher.hpp"

#include "Blocks.hpp"

#include <algorithm>
#include <cstdlib>

namespace Engine::Voxel {
namespace {

// Ambient occlusion per quad corner, in (u, v) order: (0,0), (1,0), (1,1), (0,1).
using CornerAo = std::array<std::uint8_t, 4>;

// Smooth light per corner, 0 to 255, in the same corner order.
using CornerLight = std::array<std::uint8_t, 4>;

// One cell of the 2D face mask for a slice.
struct Face {
    BlockId block = Air;  // Air means no face.
    int sign = 0;         // Direction of the normal along the sweep axis.
    CornerAo ao{};
    CornerLight sky{};
    CornerLight block_light{};

    // Merged quads share one set of corner values, so only flat faces merge.
    bool uniform() const
    {
        const auto same = [](const auto& values) { return values[0] == values[1] && values[1] == values[2] && values[2] == values[3]; };
        return same(ao) && same(sky) && same(block_light);
    }
    friend bool operator==(const Face&, const Face&) = default;
};

struct Quad {
    int axis = 0;
    int plane = 0;
    int u0 = 0;
    int v0 = 0;
    int width = 1;
    int height = 1;
};

CornerAo cornerAmbientOcclusion(const VoxelChunkSnapshot& snapshot, const std::array<int, 3>& block, int axis, int sign)
{
    const int u = (axis + 1) % 3;
    const int v = (axis + 2) % 3;
    constexpr std::array<int, 4> uDirection{ -1, 1, 1, -1 };
    constexpr std::array<int, 4> vDirection{ -1, -1, 1, 1 };

    // The layer of cells in front of the face.
    std::array<int, 3> outside = block;
    outside[axis] += sign;

    const auto occludes = [&](int du, int dv) {
        std::array<int, 3> p = outside;
        p[u] += du;
        p[v] += dv;
        return blockDefinition(snapshot.get(p[0], p[1], p[2])).castsAmbientOcclusion();
    };

    CornerAo result{};
    for (std::size_t corner = 0; corner < result.size(); ++corner) {
        const bool sideU = occludes(uDirection[corner], 0);
        const bool sideV = occludes(0, vDirection[corner]);
        const bool diagonal = occludes(uDirection[corner], vDirection[corner]);
        // Two solid sides close the corner regardless of the diagonal.
        const int level = (sideU && sideV) ? 3 : int(sideU) + int(sideV) + int(diagonal);
        result[corner] = kAoLevels[static_cast<std::size_t>(level)];
    }
    return result;
}

struct FaceLight {
    CornerLight sky{};
    CornerLight block{};
};

// Smooth lighting: the light of a corner is the mean of the four cells that meet
// there in front of the face. Opaque cells hold no light and are replaced by the
// cell in front of the face, so that occlusion is left to the ambient occlusion.
FaceLight cornerLight(const VoxelChunkSnapshot& snapshot, const std::array<int, 3>& block, int axis, int sign)
{
    const int u = (axis + 1) % 3;
    const int v = (axis + 2) % 3;
    constexpr std::array<int, 4> uDirection{ -1, 1, 1, -1 };
    constexpr std::array<int, 4> vDirection{ -1, -1, 1, 1 };

    std::array<int, 3> outside = block;
    outside[axis] += sign;

    struct Cell {
        int sky = MaxLight;
        int block = 0;
        bool opaque = false;
    };
    const auto cellAt = [&](int du, int dv) {
        std::array<int, 3> p = outside;
        p[u] += du;
        p[v] += dv;
        Cell cell;
        cell.opaque = blockDefinition(snapshot.get(p[0], p[1], p[2])).lightOpacity >= MaxLight;
        const std::uint8_t packed = snapshot.lightAt(p[0], p[1], p[2]);
        if (packed != kUnknownLight) {
            cell.sky = skyLightOf(packed);
            cell.block = blockLightOf(packed);
        }
        return cell;
    };

    Cell center = cellAt(0, 0);
    if (center.opaque)
        center = { 0, 0, true };

    FaceLight result{};
    for (std::size_t corner = 0; corner < 4; ++corner) {
        Cell sideU = cellAt(uDirection[corner], 0);
        Cell sideV = cellAt(0, vDirection[corner]);
        Cell diagonal = cellAt(uDirection[corner], vDirection[corner]);
        // Cells that are not loaded read as unknown; they are opaque only if solid.
        const bool closed = sideU.opaque && sideV.opaque;
        if (sideU.opaque)
            sideU = center;
        if (sideV.opaque)
            sideV = center;
        if (closed || diagonal.opaque)
            diagonal = center;
        const int sky = center.sky + sideU.sky + sideV.sky + diagonal.sky;
        const int blockLight = center.block + sideU.block + sideV.block + diagonal.block;
        result.sky[corner] = static_cast<std::uint8_t>((sky * 255 + 30) / 60);
        result.block[corner] = static_cast<std::uint8_t>((blockLight * 255 + 30) / 60);
    }
    return result;
}

// Water is lit by its own shader and not by the vertex colour, so its faces
// carry no AO and merge into large rectangles.
CornerAo faceAmbientOcclusion(const VoxelChunkSnapshot& snapshot, const std::array<int, 3>& block, BlockId id, int axis, int sign)
{
    if (id == Blocks::Water)
        return { kAoLevels[0], kAoLevels[0], kAoLevels[0], kAoLevels[0] };
    return cornerAmbientOcclusion(snapshot, block, axis, sign);
}

Face makeFace(const VoxelChunkSnapshot& snapshot, const std::array<int, 3>& block, BlockId id, int axis, int sign)
{
    const FaceLight light = cornerLight(snapshot, block, axis, sign);
    return { id, sign, faceAmbientOcclusion(snapshot, block, id, axis, sign), light.sky, light.block };
}

// The face, if any, between cell (slice) and cell (slice + 1) along `axis`.
Face faceBetween(const VoxelChunkSnapshot& snapshot, int axis, std::array<int, 3> lower, int slice)
{
    std::array<int, 3> upper = lower;
    upper[axis] = slice + 1;
    const BlockId a = snapshot.get(lower[0], lower[1], lower[2]);
    const BlockId b = snapshot.get(upper[0], upper[1], upper[2]);
    if (a == b)
        return {};

    if (a != Air && !blockDefinition(b).occludesFaces) {
        // Blocks in the border layer belong to the neighbouring chunk.
        if (slice < 0)
            return {};
        return makeFace(snapshot, lower, a, axis, 1);
    }
    if (b != Air && !blockDefinition(a).occludesFaces) {
        if (slice + 1 >= ChunkSize)
            return {};
        return makeFace(snapshot, upper, b, axis, -1);
    }
    return {};
}

void emitQuad(VoxelMeshData& mesh, const Face& face, const Quad& quad)
{
    const int u = (quad.axis + 1) % 3;
    const int v = (quad.axis + 2) % 3;
    const auto position = [&](int uOffset, int vOffset) {
        std::array<int, 3> p{};
        p[quad.axis] = quad.plane;
        p[u] = quad.u0 + uOffset;
        p[v] = quad.v0 + vOffset;
        return Float3{ float(p[0]), float(p[1]), float(p[2]) };
    };

    std::array<float, 3> n{};
    n[quad.axis] = float(face.sign);
    const Float3 normal{ n[0], n[1], n[2] };

    const BlockDefinition& block = blockDefinition(face.block);
    const BlockTile tile = quad.axis == 1 ? (face.sign > 0 ? block.top : block.bottom) : block.side;

    const float w = float(quad.width);
    const float h = float(quad.height);
    const std::array<Float3, 4> positions{ position(0, 0), position(quad.width, 0), position(quad.width, quad.height),
                                           position(0, quad.height) };
    // On X faces the u axis is vertical, so swap UVs to keep textures upright.
    const std::array<Float2, 4> uvs = quad.axis == 0 ? std::array<Float2, 4>{ { { 0, 0 }, { 0, w }, { h, w }, { h, 0 } } }
                                                     : std::array<Float2, 4>{ { { 0, 0 }, { w, 0 }, { w, h }, { 0, h } } };

    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    for (std::size_t i = 0; i < 4; ++i)
        mesh.vertices.push_back({ positions[i], normal, uvs[i], static_cast<std::uint32_t>(tile), float(face.ao[i]) / 255.0f, face.sky[i],
                                  face.block_light[i], 0 });

    // Split along the diagonal whose corners are most alike to hide shading seams.
    const auto brightness = [&](std::size_t corner) {
        return float(face.ao[corner]) * float(std::max(face.sky[corner], face.block_light[corner])) / 255.0f;
    };
    const bool flip = std::abs(brightness(1) - brightness(3)) < std::abs(brightness(0) - brightness(2));
    std::array<std::uint32_t, 6> order =
        flip ? std::array<std::uint32_t, 6>{ 0, 1, 3, 1, 2, 3 } : std::array<std::uint32_t, 6>{ 0, 1, 2, 0, 2, 3 };
    // Reverse the winding for faces pointing down the axis.
    if (face.sign < 0) {
        std::swap(order[1], order[2]);
        std::swap(order[4], order[5]);
    }
    std::vector<std::uint32_t>& indices = face.block == Blocks::Water ? mesh.waterIndices : mesh.indices;
    for (const std::uint32_t corner : order)
        indices.push_back(base + corner);
}

// Merges equal faces of a slice into rectangles. Faces with an AO or light
// gradient stay as unit quads so that the gradient is not flattened.
void emitSlice(VoxelMeshData& mesh, std::array<Face, ChunkSize * ChunkSize>& mask, int axis, int plane)
{
    constexpr int n = ChunkSize;
    const auto at = [&](int i, int j) -> Face& { return mask[static_cast<std::size_t>(i + n * j)]; };

    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n;) {
            const Face face = at(i, j);
            if (face.block == Air) {
                ++i;
                continue;
            }

            int width = 1;
            int height = 1;
            if (face.uniform()) {
                while (i + width < n && at(i + width, j) == face)
                    ++width;
                const auto rowMatches = [&](int row) {
                    for (int k = 0; k < width; ++k)
                        if (at(i + k, row) != face)
                            return false;
                    return true;
                };
                while (j + height < n && rowMatches(j + height))
                    ++height;
            }

            emitQuad(mesh, face, { axis, plane, i, j, width, height });

            for (int row = 0; row < height; ++row)
                for (int column = 0; column < width; ++column)
                    at(i + column, j + row) = {};
            i += width;
        }
    }
}

}  // namespace

VoxelMeshData GreedyMesher::build(const VoxelWorld& world, Int3 chunkCoord)
{
    return build(world.snapshotChunk(chunkCoord));
}

VoxelMeshData GreedyMesher::build(const VoxelChunkSnapshot& snapshot)
{
    VoxelMeshData mesh;
    if (!snapshot.hasCenterChunk)
        return mesh;

    std::array<Face, ChunkSize * ChunkSize> mask{};
    for (int axis = 0; axis < 3; ++axis) {
        const int u = (axis + 1) % 3;
        const int v = (axis + 2) % 3;
        // Slice -1 and slice ChunkSize-1 are the two chunk borders.
        for (int slice = -1; slice < ChunkSize; ++slice) {
            for (int j = 0; j < ChunkSize; ++j) {
                for (int i = 0; i < ChunkSize; ++i) {
                    std::array<int, 3> lower{};
                    lower[axis] = slice;
                    lower[u] = i;
                    lower[v] = j;
                    mask[static_cast<std::size_t>(i + ChunkSize * j)] = faceBetween(snapshot, axis, lower, slice);
                }
            }
            emitSlice(mesh, mask, axis, slice + 1);
        }
    }
    return mesh;
}

}  // namespace Engine::Voxel
