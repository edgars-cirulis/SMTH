#include "GreedyMesher.hpp"

#include "Blocks.hpp"
#include "Fluids.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>

namespace Engine::Voxel {
namespace {

// Ambient occlusion per quad corner, in (u, v) order: (0,0), (1,0), (1,1), (0,1).
using CornerAo = std::array<std::uint8_t, 4>;

// Smooth light per corner, 0 to 255, in the same corner order.
using CornerLight = std::array<std::uint8_t, 4>;

// Water depth per corner in blocks, in the same corner order.
using CornerDepth = std::array<std::uint8_t, 4>;

// How far each corner of a water face lies below the top of its block, in sixteenths of a block, in the same
// corner order. Only the corners at the top of the block can be lowered: the surface of the water.
using CornerDrop = std::array<std::uint8_t, 4>;

// One cell of the 2D face mask for a slice.
struct Face {
    BlockId block = Air;  // Air means no face.
    int sign = 0;         // Direction of the normal along the sweep axis.
    CornerAo ao{};
    CornerLight sky{};
    CornerLight block_light{};
    CornerDepth depth{};
    CornerDrop drop{};

    // Merged quads share one set of corner values, so only flat faces merge.
    bool uniform() const
    {
        const auto same = [](const auto& values) { return values[0] == values[1] && values[1] == values[2] && values[2] == values[3]; };
        return same(ao) && same(sky) && same(block_light) && same(depth) && same(drop);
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
    if (isWater(id))
        return { kAoLevels[0], kAoLevels[0], kAoLevels[0], kAoLevels[0] };
    return cornerAmbientOcclusion(snapshot, block, axis, sign);
}

// Blocks of water below the top of the column at (x, z), counted from the water block at height y and
// capped. Land, air or a lower water level beside it count 0: that is where the shore is. Water that
// runs below the snapshot is as deep as the cap.
int columnWaterDepth(const VoxelChunkSnapshot& snapshot, int x, int y, int z)
{
    if (!isWater(snapshot.get(x, y, z)))
        return 0;
    int depth = 0;
    for (int level = y; depth < kWaterDepthCap; --level, ++depth) {
        if (level < -1)
            return kWaterDepthCap;
        if (!isWater(snapshot.get(x, level, z)))
            break;
    }
    return depth;
}

// The depth of the water under each corner of a face, as the shallowest of the four columns that meet
// there: a corner on the shore reads 0 and the depth grows over the first blocks into the water. Only
// the top of the water is looked at in the shader; other faces get the cap so they still merge.
CornerDepth cornerWaterDepth(const VoxelChunkSnapshot& snapshot, const std::array<int, 3>& block, BlockId id, int axis, int sign)
{
    constexpr auto cap = static_cast<std::uint8_t>(kWaterDepthCap);
    if (!isWater(id))
        return {};
    if (axis != 1 || sign < 0)
        return { cap, cap, cap, cap };

    // For a face on the y axis u runs along z and v along x (see emitQuad).
    constexpr std::array<int, 4> uDirection{ -1, 1, 1, -1 };
    constexpr std::array<int, 4> vDirection{ -1, -1, 1, 1 };
    const auto depthAt = [&](int dx, int dz) { return columnWaterDepth(snapshot, block[0] + dx, block[1], block[2] + dz); };

    CornerDepth result{};
    for (std::size_t corner = 0; corner < result.size(); ++corner) {
        const int dz = uDirection[corner];
        const int dx = vDirection[corner];
        const int shallowest = std::min(std::min(depthAt(0, 0), depthAt(dx, 0)), std::min(depthAt(0, dz), depthAt(dx, dz)));
        result[corner] = static_cast<std::uint8_t>(shallowest);
    }
    return result;
}

// The depth value of a solid face (see VoxelVertex::waterDepth): 0 when the cell in front of it is not water,
// otherwise 1 plus the blocks of water from that cell upwards, to kSubmergedCap. The same for all four corners,
// so that faces in the same water still merge.
CornerDepth submergedDepth(const VoxelChunkSnapshot& snapshot, const std::array<int, 3>& block, int axis, int sign)
{
    std::array<int, 3> front = block;
    front[axis] += sign;
    if (!isWater(snapshot.get(front[0], front[1], front[2])))
        return {};
    int above = 0;
    while (above < kSubmergedCap && isWater(snapshot.get(front[0], front[1] + above, front[2])))
        ++above;
    const auto value = static_cast<std::uint8_t>(1 + above);
    return { value, value, value, value };
}

// The drop of the corners of a water face (see CornerDrop): the water surface at each top corner of the block,
// which slopes between blocks of different levels. Faces that are not at the top of the block are not lowered.
CornerDrop cornerWaterDrop(const VoxelChunkSnapshot& snapshot, const std::array<int, 3>& block, BlockId id, int axis, int sign)
{
    CornerDrop drops{};
    if (!isWater(id) || (axis == 1 && sign < 0))
        return drops;
    const auto blockAt = [&](int x, int y, int z) { return snapshot.get(x, y, z); };
    const auto drop = [&](int dx, int dz) {
        return static_cast<std::uint8_t>(kFullWaterHeight - waterCornerHeight(blockAt, block[0], block[1], block[2], dx, dz));
    };
    if (axis == 1) {
        // u runs along z and v along x (see emitQuad).
        constexpr std::array<int, 4> uDirection{ -1, 1, 1, -1 };
        constexpr std::array<int, 4> vDirection{ -1, -1, 1, 1 };
        for (std::size_t corner = 0; corner < drops.size(); ++corner)
            drops[corner] = drop(vDirection[corner], uDirection[corner]);
    } else if (axis == 0) {
        // u is vertical and v runs along z: the corners at the top are the second and the third.
        drops[1] = drop(sign, -1);
        drops[2] = drop(sign, 1);
    } else {
        // u runs along x and v is vertical: the corners at the top are the third and the fourth.
        drops[2] = drop(1, sign);
        drops[3] = drop(-1, sign);
    }
    return drops;
}

Face makeFace(const VoxelChunkSnapshot& snapshot, const std::array<int, 3>& block, BlockId id, int axis, int sign)
{
    const FaceLight light = cornerLight(snapshot, block, axis, sign);
    // All kinds of water look the same and merge: how high it stands is in the drop.
    const BlockId kind = isWater(id) ? Blocks::Water : id;
    return { kind,
             sign,
             faceAmbientOcclusion(snapshot, block, id, axis, sign),
             light.sky,
             light.block,
             isWater(id) ? cornerWaterDepth(snapshot, block, id, axis, sign) : submergedDepth(snapshot, block, axis, sign),
             cornerWaterDrop(snapshot, block, id, axis, sign) };
}

// The face, if any, between cell (slice) and cell (slice + 1) along `axis`.
Face faceBetween(const VoxelChunkSnapshot& snapshot, int axis, std::array<int, 3> lower, int slice)
{
    std::array<int, 3> upper = lower;
    upper[axis] = slice + 1;
    const BlockId a = snapshot.get(lower[0], lower[1], lower[2]);
    const BlockId b = snapshot.get(upper[0], upper[1], upper[2]);
    // No face between two blocks of water, whatever their levels: the surfaces meet at the corners.
    if (a == b || (isWater(a) && isWater(b)))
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
    // u runs along the tangent and v against the bitangent of mesh.vert (see voxel_vertex.glsl), so a tile
    // looks upright and unmirrored from outside. X faces: u is vertical and v runs along z. Z faces: u runs
    // along x and v is vertical. Y faces: u runs along z and v along x. Keep in sync with PackedVertex.hpp and
    // shaders/voxel_vertex.glsl, which derive the same coordinates from the position.
    const float facing = float(face.sign);
    std::array<Float2, 4> uvs;
    if (quad.axis == 0)
        uvs = { { { 0, 0 }, { 0, -w }, { -facing * h, -w }, { -facing * h, 0 } } };
    else  // Y and Z faces share their coordinates.
        uvs = { { { 0, 0 }, { facing * w, 0 }, { facing * w, -h }, { 0, -h } } };

    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    for (std::size_t i = 0; i < 4; ++i) {
        // The surface of water is lowered at the corners: whole sixteenths, which a vertex can hold.
        Float3 where = positions[i];
        where.y -= float(face.drop[i]) / float(kFullWaterHeight);
        // The corners run (0, 0), (w, 0), (w, h), (0, h): far along u for 1 and 2, far along v for 2 and 3.
        const std::uint8_t corner = static_cast<std::uint8_t>((i == 1 || i == 2 ? 1 : 0) | (i >= 2 ? 2 : 0));
        mesh.vertices.push_back({ where, normal, uvs[i], static_cast<std::uint32_t>(tile), float(face.ao[i]) / 255.0f, face.sky[i],
                                  face.block_light[i], face.depth[i], corner });
    }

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
    std::vector<std::uint32_t>& indices = isWater(face.block) ? mesh.waterIndices : mesh.indices;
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
            if (at(i, j).block == Air) {
                ++i;
                continue;
            }
            const Face face = at(i, j);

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

    // The mask is empty between slices: emitSlice clears every face it takes, and that is all of them.
    std::array<Face, ChunkSize * ChunkSize> mask{};
    // Distance between neighbouring cells along x, y and z in the snapshot.
    constexpr auto distance = [](int x, int y, int z) {
        return static_cast<std::ptrdiff_t>(VoxelChunkSnapshot::index(x, y, z)) -
               static_cast<std::ptrdiff_t>(VoxelChunkSnapshot::index(0, 0, 0));
    };
    constexpr std::array<std::ptrdiff_t, 3> stride{ distance(1, 0, 0), distance(0, 1, 0), distance(0, 0, 1) };
    for (int axis = 0; axis < 3; ++axis) {
        const int u = (axis + 1) % 3;
        const int v = (axis + 2) % 3;
        // Slice -1 and slice ChunkSize-1 are the two chunk borders.
        for (int slice = -1; slice < ChunkSize; ++slice) {
            std::size_t faces = 0;
            const std::ptrdiff_t sliceStart = static_cast<std::ptrdiff_t>(VoxelChunkSnapshot::index(0, 0, 0)) + slice * stride[axis];
            for (int j = 0; j < ChunkSize; ++j) {
                for (int i = 0; i < ChunkSize; ++i) {
                    // Most cells have the same block on both sides, and then there is no face.
                    const auto lowerIndex = static_cast<std::size_t>(sliceStart + i * stride[u] + j * stride[v]);
                    if (snapshot.blocks[lowerIndex] == snapshot.blocks[lowerIndex + static_cast<std::size_t>(stride[axis])])
                        continue;
                    std::array<int, 3> lower{};
                    lower[axis] = slice;
                    lower[u] = i;
                    lower[v] = j;
                    const Face face = faceBetween(snapshot, axis, lower, slice);
                    if (face.block == Air)
                        continue;
                    mask[static_cast<std::size_t>(i + ChunkSize * j)] = face;
                    ++faces;
                }
            }
            if (faces > 0)
                emitSlice(mesh, mask, axis, slice + 1);
        }
    }
    return mesh;
}

}  // namespace Engine::Voxel
