#include "GreedyMesher.hpp"

#include <array>
#include <cstdint>

namespace Engine::Voxel {
namespace {
struct MaskCell {
    BlockId block = Air;
    std::int8_t sign = 0;
};

Float3 axisNormal(int axis, float sign)
{
    Float3 n{};
    if (axis == 0)
        n.x = sign;
    if (axis == 1)
        n.y = sign;
    if (axis == 2)
        n.z = sign;
    return n;
}

Float3 makePosition(const int p[3], const int axis, const int u, const int v, int plane, int uPos, int vPos)
{
    int c[3]{};
    c[axis] = plane;
    c[u] = uPos;
    c[v] = vPos;
    return { float(p[0] + c[0]), float(p[1] + c[1]), float(p[2] + c[2]) };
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
              int sign)
{
    const int origin[3] = { chunkCoord.x * ChunkSize, chunkCoord.y * ChunkSize, chunkCoord.z * ChunkSize };
    const Float3 normal = axisNormal(axis, float(sign));
    const Float3 p0 = makePosition(origin, axis, u, v, plane, u0, v0);
    const Float3 p1 = makePosition(origin, axis, u, v, plane, u0 + width, v0);
    const Float3 p2 = makePosition(origin, axis, u, v, plane, u0 + width, v0 + height);
    const Float3 p3 = makePosition(origin, axis, u, v, plane, u0, v0 + height);

    const std::uint8_t texture = axis == 1 ? (sign > 0 ? definition.topTexture : definition.bottomTexture) : definition.sideTexture;
    const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());
    const auto addVertex = [&](Float3 position, Float2 uv) {
        VoxelVertex vertex{};
        vertex.position = position;
        vertex.normal = normal;
        vertex.uv = uv;
        vertex.color = definition.color;
        vertex.block = definition.id;
        vertex.textureTile = texture;
        mesh.vertices.push_back(vertex);
    };
    if (axis == 0) {
        // For X-facing walls the cyclic mesh axes put world Y in U; rotate the
        // UVs so vertical grass/bark features remain upright on both X and Z faces.
        addVertex(p0, { 0.0f, 0.0f });
        addVertex(p1, { 0.0f, float(width) });
        addVertex(p2, { float(height), float(width) });
        addVertex(p3, { float(height), 0.0f });
    } else {
        addVertex(p0, { 0.0f, 0.0f });
        addVertex(p1, { float(width), 0.0f });
        addVertex(p2, { float(width), float(height) });
        addVertex(p3, { 0.0f, float(height) });
    }

    if (sign > 0) {
        mesh.indices.insert(mesh.indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    } else {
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

    // The slice ranges from -1 to n-1 so both the negative and positive chunk
    // boundaries are tested against their neighbouring chunks.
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
                        cell = { idA, 1 };
                    } else if (idB != Air && idA != idB && !defA.occludesFaces) {
                        cell = { idB, -1 };
                    }
                    mask[static_cast<std::size_t>(i + n * j)] = cell;
                }
            }

            // Greedily merge adjacent coplanar faces with the same block and sign.
            for (int j = 0; j < n; ++j) {
                for (int i = 0; i < n;) {
                    const MaskCell cell = mask[static_cast<std::size_t>(i + n * j)];
                    if (cell.block == Air) {
                        ++i;
                        continue;
                    }

                    int width = 1;
                    while (i + width < n) {
                        const MaskCell next = mask[static_cast<std::size_t>(i + width + n * j)];
                        if (next.block != cell.block || next.sign != cell.sign)
                            break;
                        ++width;
                    }

                    int height = 1;
                    bool extend = true;
                    while (j + height < n && extend) {
                        for (int k = 0; k < width; ++k) {
                            const MaskCell next = mask[static_cast<std::size_t>(i + k + n * (j + height))];
                            if (next.block != cell.block || next.sign != cell.sign) {
                                extend = false;
                                break;
                            }
                        }
                        if (extend)
                            ++height;
                    }

                    const BlockDefinition& definition = blocks.get(cell.block);
                    emitQuad(mesh, chunkCoord, definition, axis, u, v, slice + 1, i, j, width, height, cell.sign);
                    for (int row = 0; row < height; ++row)
                        for (int col = 0; col < width; ++col)
                            mask[static_cast<std::size_t>(i + col + n * (j + row))] = {};
                    i += width;
                }
            }
        }
    }
    return mesh;
}

}  // namespace Engine::Voxel
