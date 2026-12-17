#include "GreedyMesher.hpp"

#include "Blocks.hpp"

#include <cstdlib>

namespace Engine::Voxel {
namespace {

// Ambient occlusion per quad corner, in (u, v) order: (0,0), (1,0), (1,1), (0,1).
using CornerAo = std::array<std::uint8_t, 4>;

// One cell of the 2D face mask for a slice.
struct Face {
    BlockId block = Air;  // Air means no face.
    int sign = 0;         // Direction of the normal along the sweep axis.
    CornerAo ao{};

    bool uniformAo() const { return ao[0] == ao[1] && ao[1] == ao[2] && ao[2] == ao[3]; }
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
        return { a, 1, cornerAmbientOcclusion(snapshot, lower, axis, 1) };
    }
    if (b != Air && !blockDefinition(a).occludesFaces) {
        if (slice + 1 >= ChunkSize)
            return {};
        return { b, -1, cornerAmbientOcclusion(snapshot, upper, axis, -1) };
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
        mesh.vertices.push_back({ positions[i], normal, uvs[i], static_cast<std::uint32_t>(tile), float(face.ao[i]) / 255.0f });

    // Split along the diagonal whose corners are most alike to hide AO seams.
    const bool flip = std::abs(int(face.ao[1]) - int(face.ao[3])) < std::abs(int(face.ao[0]) - int(face.ao[2]));
    std::array<std::uint32_t, 6> order =
        flip ? std::array<std::uint32_t, 6>{ 0, 1, 3, 1, 2, 3 } : std::array<std::uint32_t, 6>{ 0, 1, 2, 0, 2, 3 };
    // Reverse the winding for faces pointing down the axis.
    if (face.sign < 0) {
        std::swap(order[1], order[2]);
        std::swap(order[4], order[5]);
    }
    for (const std::uint32_t corner : order)
        mesh.indices.push_back(base + corner);
}

// Merges equal faces of a slice into rectangles. Faces with an AO gradient stay
// as unit quads so that the gradient is not flattened.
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
            if (face.uniformAo()) {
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
