#include "GreedyMesher.hpp"
#include "VoxelAoPolicy.hpp"

#include <array>
#include <cmath>
#include <cstdint>

namespace Engine::Voxel {
namespace {
struct MaskCell {
    BlockId block = Air;
    std::int8_t sign = 0;
    // AO follows the quad's vertex order: lower-left, lower-right,
    // upper-right, upper-left in the mesher's (u, v) plane.
    std::array<std::uint8_t, 4> ao{ 255, 255, 255, 255 };
};

Float3 axisNormal(int axis, float sign)
{
    Float3 normal{};
    if (axis == 0)
        normal.x = sign;
    if (axis == 1)
        normal.y = sign;
    if (axis == 2)
        normal.z = sign;
    return normal;
}

Float3 makePosition(const int origin[3], int axis, int u, int v, int plane, int uPosition, int vPosition)
{
    int coordinate[3]{};
    coordinate[axis] = plane;
    coordinate[u] = uPosition;
    coordinate[v] = vPosition;
    return { float(origin[0] + coordinate[0]), float(origin[1] + coordinate[1]), float(origin[2] + coordinate[2]) };
}

bool uniformAo(const std::array<std::uint8_t, 4>& ao)
{
    return ao[0] == ao[1] && ao[1] == ao[2] && ao[2] == ao[3];
}

std::array<std::uint8_t, 4> faceCornerAmbientOcclusion(const VoxelChunkSnapshot& snapshot,
                                                       const BlockRegistry& blocks,
                                                       const int source[3],
                                                       int axis,
                                                       int u,
                                                       int v,
                                                       int sign)
{
    // The four directions correspond exactly to emitQuad's p0, p1, p2, p3.
    constexpr std::array<int, 4> uDirections{ -1, 1, 1, -1 };
    constexpr std::array<int, 4> vDirections{ -1, -1, 1, 1 };

    const auto isOccluder = [&](int x, int y, int z) { return blocks.get(snapshot.getBlock(x, y, z)).castsAmbientOcclusion; };

    std::array<std::uint8_t, 4> result{};
    for (std::size_t corner = 0; corner < result.size(); ++corner) {
        int outside[3]{ source[0], source[1], source[2] };
        outside[axis] += sign;

        int sideU[3]{ outside[0], outside[1], outside[2] };
        int sideV[3]{ outside[0], outside[1], outside[2] };
        int diagonal[3]{ outside[0], outside[1], outside[2] };
        sideU[u] += uDirections[corner];
        sideV[v] += vDirections[corner];
        diagonal[u] += uDirections[corner];
        diagonal[v] += vDirections[corner];

        const bool blocksU = isOccluder(sideU[0], sideU[1], sideU[2]);
        const bool blocksV = isOccluder(sideV[0], sideV[1], sideV[2]);
        const bool blocksCorner = isOccluder(diagonal[0], diagonal[1], diagonal[2]);
        const int occlusion = (blocksU && blocksV) ? 3 : int(blocksU) + int(blocksV) + int(blocksCorner);

        // Four stable AO levels. A corner is never fully black; direct light is
        // still evaluated independently in the material shader.
        result[corner] = voxelAoForOcclusion(occlusion);
    }
    return result;
}

void emitQuad(VoxelMeshData& mesh,
              Int3 chunkCoord,
              const BlockDefinition& definition,
              int axis,
              int u,
              int v,
              int plane,
              int u0,
              int v0,
              int width,
              int height,
              int sign,
              const std::array<std::uint8_t, 4>& cornerAo)
{
    const int origin[3] = { chunkCoord.x * ChunkSize, chunkCoord.y * ChunkSize, chunkCoord.z * ChunkSize };
    const Float3 normal = axisNormal(axis, float(sign));
    const Float3 p0 = makePosition(origin, axis, u, v, plane, u0, v0);
    const Float3 p1 = makePosition(origin, axis, u, v, plane, u0 + width, v0);
    const Float3 p2 = makePosition(origin, axis, u, v, plane, u0 + width, v0 + height);
    const Float3 p3 = makePosition(origin, axis, u, v, plane, u0, v0 + height);

    const std::uint8_t texture = axis == 1 ? (sign > 0 ? definition.topTexture : definition.bottomTexture) : definition.sideTexture;
    const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());
    const auto addVertex = [&](Float3 position, Float2 uv, std::uint8_t ao) {
        VoxelVertex vertex{};
        vertex.position = position;
        vertex.normal = normal;
        vertex.uv = uv;
        vertex.color = definition.color;
        vertex.block = definition.id;
        vertex.textureTile = texture;
        vertex.ambientOcclusion = float(ao) / 255.0f;
        mesh.vertices.push_back(vertex);
    };

    if (axis == 0) {
        // Keep vertical features upright on X-facing walls.
        addVertex(p0, { 0.0f, 0.0f }, cornerAo[0]);
        addVertex(p1, { 0.0f, float(width) }, cornerAo[1]);
        addVertex(p2, { float(height), float(width) }, cornerAo[2]);
        addVertex(p3, { float(height), 0.0f }, cornerAo[3]);
    } else {
        addVertex(p0, { 0.0f, 0.0f }, cornerAo[0]);
        addVertex(p1, { float(width), 0.0f }, cornerAo[1]);
        addVertex(p2, { float(width), float(height) }, cornerAo[2]);
        addVertex(p3, { 0.0f, float(height) }, cornerAo[3]);
    }

    // Choose the diagonal that connects the more similar opposite corners.
    // This reduces visible triangle gradients while preserving all four AO
    // values. Winding remains consistent with the face normal on both sides.
    const int diagonal02 = std::abs(int(cornerAo[0]) - int(cornerAo[2]));
    const int diagonal13 = std::abs(int(cornerAo[1]) - int(cornerAo[3]));
    const bool useDiagonal13 = diagonal13 < diagonal02;
    if (sign > 0) {
        if (useDiagonal13)
            mesh.indices.insert(mesh.indices.end(), { base, base + 1, base + 3, base + 1, base + 2, base + 3 });
        else
            mesh.indices.insert(mesh.indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    } else {
        if (useDiagonal13)
            mesh.indices.insert(mesh.indices.end(), { base, base + 3, base + 1, base + 1, base + 3, base + 2 });
        else
            mesh.indices.insert(mesh.indices.end(), { base, base + 3, base + 2, base, base + 2, base + 1 });
    }
}
}  // namespace

VoxelMeshData GreedyMesher::build(const VoxelWorld& world, Int3 chunkCoord, const BlockRegistry& blocks)
{
    return build(world.snapshotChunk(chunkCoord), blocks);
}

VoxelMeshData GreedyMesher::build(const VoxelChunkSnapshot& snapshot, const BlockRegistry& blocks)
{
    VoxelMeshData mesh;
    if (!snapshot.hasCenterChunk)
        return mesh;

    const Int3 chunkCoord = snapshot.coordinate;
    constexpr int n = ChunkSize;
    std::array<MaskCell, n * n> mask{};

    // Slice -1 tests the negative chunk boundary; slice n-1 tests its positive
    // boundary. The immutable snapshot provides the one-voxel neighbour halo.
    for (int axis = 0; axis < 3; ++axis) {
        const int u = (axis + 1) % 3;
        const int v = (axis + 2) % 3;
        for (int slice = -1; slice < n; ++slice) {
            for (int j = 0; j < n; ++j) {
                for (int i = 0; i < n; ++i) {
                    int a[3]{};
                    int b[3]{};
                    a[axis] = slice;
                    b[axis] = slice + 1;
                    a[u] = b[u] = i;
                    a[v] = b[v] = j;

                    const int worldA[3] = { chunkCoord.x * n + a[0], chunkCoord.y * n + a[1], chunkCoord.z * n + a[2] };
                    const int worldB[3] = { chunkCoord.x * n + b[0], chunkCoord.y * n + b[1], chunkCoord.z * n + b[2] };
                    const BlockId idA = snapshot.getBlock(worldA[0], worldA[1], worldA[2]);
                    const BlockId idB = snapshot.getBlock(worldB[0], worldB[1], worldB[2]);
                    const auto& defA = blocks.get(idA);
                    const auto& defB = blocks.get(idB);

                    MaskCell cell{};
                    if (idA != Air && idA != idB && !defB.occludesFaces) {
                        cell.block = idA;
                        cell.sign = 1;
                        cell.ao = faceCornerAmbientOcclusion(snapshot, blocks, worldA, axis, u, v, 1);
                    } else if (idB != Air && idA != idB && !defA.occludesFaces) {
                        cell.block = idB;
                        cell.sign = -1;
                        cell.ao = faceCornerAmbientOcclusion(snapshot, blocks, worldB, axis, u, v, -1);
                    }
                    mask[static_cast<std::size_t>(i + n * j)] = cell;
                }
            }

            // Greedy merging remains aggressive for unoccluded regions. Faces
            // with a real AO gradient stay as unit quads so their four corner
            // values are preserved rather than flattened to one average.
            for (int j = 0; j < n; ++j) {
                for (int i = 0; i < n;) {
                    const MaskCell cell = mask[static_cast<std::size_t>(i + n * j)];
                    if (cell.block == Air) {
                        ++i;
                        continue;
                    }

                    const bool mergeableAo = uniformAo(cell.ao);
                    const std::uint8_t uniformValue = cell.ao[0];
                    int width = 1;
                    if (mergeableAo) {
                        while (i + width < n) {
                            const MaskCell& next = mask[static_cast<std::size_t>(i + width + n * j)];
                            if (next.block != cell.block || next.sign != cell.sign || !uniformAo(next.ao) || next.ao[0] != uniformValue)
                                break;
                            ++width;
                        }
                    }

                    int height = 1;
                    bool extend = mergeableAo;
                    while (j + height < n && extend) {
                        for (int k = 0; k < width; ++k) {
                            const MaskCell& next = mask[static_cast<std::size_t>(i + k + n * (j + height))];
                            if (next.block != cell.block || next.sign != cell.sign || !uniformAo(next.ao) || next.ao[0] != uniformValue) {
                                extend = false;
                                break;
                            }
                        }
                        if (extend)
                            ++height;
                    }

                    const BlockDefinition& definition = blocks.get(cell.block);
                    std::array<std::uint8_t, 4> quadAo = cell.ao;
                    if (mergeableAo)
                        quadAo.fill(uniformValue);
                    emitQuad(mesh, chunkCoord, definition, axis, u, v, slice + 1, i, j, width, height, cell.sign, quadAo);

                    for (int row = 0; row < height; ++row) {
                        for (int col = 0; col < width; ++col)
                            mask[static_cast<std::size_t>(i + col + n * (j + row))] = {};
                    }
                    i += width;
                }
            }
        }
    }

    return mesh;
}

}  // namespace Engine::Voxel
