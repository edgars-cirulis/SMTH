#include "GreedyMesher.hpp"

#include "BlockShapes.hpp"
#include "Blocks.hpp"
#include "ChunkVisibility.hpp"
#include "Fluids.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>

namespace Engine::Voxel {
namespace {
using CornerAo = std::array<std::uint8_t, 4>;

using CornerLight = std::array<std::uint8_t, 4>;

using CornerDepth = std::array<std::uint8_t, 4>;

using CornerDrop = std::array<std::uint8_t, 4>;

using IndexGroups = std::array<std::vector<std::uint32_t>, kFaceGroups>;

struct Face {
    BlockId block = Air;
    int sign = 0;
    CornerAo ao{};
    CornerLight sky{};
    CornerLight block_light{};
    CornerDepth depth{};
    CornerDrop drop{};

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
        const int level = (sideU && sideV) ? 3 : int(sideU) + int(sideV) + int(diagonal);
        result[corner] = kAoLevels[static_cast<std::size_t>(level)];
    }
    return result;
}

struct FaceLight {
    CornerLight sky{};
    CornerLight block{};
};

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
        cell.opaque = blockDefinition(snapshot.get(p[0], p[1], p[2])).blocksLight();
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

CornerAo faceAmbientOcclusion(const VoxelChunkSnapshot& snapshot, const std::array<int, 3>& block, BlockId id, int axis, int sign)
{
    if (isWater(id))
        return { kAoLevels[0], kAoLevels[0], kAoLevels[0], kAoLevels[0] };
    return cornerAmbientOcclusion(snapshot, block, axis, sign);
}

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

CornerDepth cornerWaterDepth(const VoxelChunkSnapshot& snapshot, const std::array<int, 3>& block, BlockId id, int axis, int sign)
{
    constexpr auto cap = static_cast<std::uint8_t>(kWaterDepthCap);
    if (!isWater(id))
        return {};
    if (axis != 1 || sign < 0)
        return { cap, cap, cap, cap };

    constexpr std::array<int, 4> uDirection{ -1, 1, 1, -1 };
    constexpr std::array<int, 4> vDirection{ -1, -1, 1, 1 };
    const auto depthAt = [&](int dx, int dz) { return columnWaterDepth(snapshot, block[0] + dx, block[1], block[2] + dz); };

    CornerDepth result{};
    for (std::size_t corner = 0; corner < result.size(); ++corner) {
        const int dz = uDirection[corner];
        const int dx = vDirection[corner];
        const std::array<int, 4> columns{ depthAt(0, 0), depthAt(dx, 0), depthAt(0, dz), depthAt(dx, dz) };
        int shallowest = kWaterDepthCap;
        bool touchesLand = false;
        for (const int column : columns) {
            if (column > 0)
                shallowest = std::min(shallowest, column);
            else
                touchesLand = true;
        }
        result[corner] = static_cast<std::uint8_t>(touchesLand && shallowest < kShoreDepth ? 0 : shallowest);
    }
    return result;
}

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
        constexpr std::array<int, 4> uDirection{ -1, 1, 1, -1 };
        constexpr std::array<int, 4> vDirection{ -1, -1, 1, 1 };
        for (std::size_t corner = 0; corner < drops.size(); ++corner)
            drops[corner] = drop(vDirection[corner], uDirection[corner]);
    } else if (axis == 0) {
        drops[1] = drop(sign, -1);
        drops[2] = drop(sign, 1);
    } else {
        drops[2] = drop(1, sign);
        drops[3] = drop(-1, sign);
    }
    return drops;
}

Face makeFace(const VoxelChunkSnapshot& snapshot, const std::array<int, 3>& block, BlockId id, int axis, int sign)
{
    const FaceLight light = cornerLight(snapshot, block, axis, sign);
    const BlockId kind = isWater(id) ? Blocks::Water : id;
    return { kind,
             sign,
             faceAmbientOcclusion(snapshot, block, id, axis, sign),
             light.sky,
             light.block,
             isWater(id) ? cornerWaterDepth(snapshot, block, id, axis, sign) : submergedDepth(snapshot, block, axis, sign),
             cornerWaterDrop(snapshot, block, id, axis, sign) };
}

Face faceBetween(const VoxelChunkSnapshot& snapshot, int axis, std::array<int, 3> lower, int slice)
{
    std::array<int, 3> upper = lower;
    upper[axis] = slice + 1;
    const BlockId a = snapshot.get(lower[0], lower[1], lower[2]);
    const BlockId b = snapshot.get(upper[0], upper[1], upper[2]);
    if (a == b || (isWater(a) && isWater(b)))
        return {};

    if (a != Air && !isPlant(a) && !isShaped(a) && !blockDefinition(b).occludesFaces) {
        if (slice < 0)
            return {};
        if (isWater(a) && slice + 1 >= ChunkSize && snapshot.sideUnloaded(axis, 1))
            return {};
        return makeFace(snapshot, lower, a, axis, 1);
    }
    if (b != Air && !isPlant(b) && !isShaped(b) && !blockDefinition(a).occludesFaces) {
        if (slice + 1 >= ChunkSize)
            return {};
        if (isWater(b) && slice < 0 && snapshot.sideUnloaded(axis, -1))
            return {};
        return makeFace(snapshot, upper, b, axis, -1);
    }
    return {};
}

bool coversWater(const VoxelChunkSnapshot& snapshot, const std::array<int, 3>& lower, int slice)
{
    const BlockId water = snapshot.get(lower[0], lower[1], lower[2]);
    if (!isWater(water))
        return false;
    const BlockId above = snapshot.get(lower[0], slice + 1, lower[2]);
    return above != Air && !isWater(above) && !isPlant(above) && blockDefinition(above).occludesFaces;
}

void pushQuadIndices(std::vector<std::uint32_t>& indices,
                     std::uint32_t base,
                     const CornerAo& ao,
                     const CornerLight& sky,
                     const CornerLight& blockLight,
                     int sign)
{
    const auto brightness = [&](std::size_t corner) {
        return float(ao[corner]) * float(std::max(sky[corner], blockLight[corner])) / 255.0f;
    };
    const bool flip = std::abs(brightness(1) - brightness(3)) < std::abs(brightness(0) - brightness(2));
    std::array<std::uint32_t, 6> order =
        flip ? std::array<std::uint32_t, 6>{ 0, 1, 3, 1, 2, 3 } : std::array<std::uint32_t, 6>{ 0, 1, 2, 0, 2, 3 };
    if (sign < 0) {
        std::swap(order[1], order[2]);
        std::swap(order[4], order[5]);
    }
    for (const std::uint32_t corner : order)
        indices.push_back(base + corner);
}

void emitQuad(VoxelMeshData& mesh, IndexGroups& groups, const Face& face, const Quad& quad)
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
    const float facing = float(face.sign);
    std::array<Float2, 4> uvs;
    if (quad.axis == 0)
        uvs = { { { 0, 0 }, { 0, -w }, { -facing * h, -w }, { -facing * h, 0 } } };
    else
        uvs = { { { 0, 0 }, { facing * w, 0 }, { facing * w, -h }, { 0, -h } } };

    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    for (std::size_t i = 0; i < 4; ++i) {
        Float3 where = positions[i];
        where.y -= float(face.drop[i]) / float(kFullWaterHeight);
        const std::uint8_t corner = static_cast<std::uint8_t>((i == 1 || i == 2 ? 1 : 0) | (i >= 2 ? 2 : 0));
        mesh.vertices.push_back({ where, normal, uvs[i], static_cast<std::uint32_t>(tile), float(face.ao[i]) / 255.0f, face.sky[i],
                                  face.block_light[i], face.depth[i], corner });
    }

    const bool bothSides = !blockDefinition(face.block).occludesFaces;
    std::vector<std::uint32_t>& indices =
        isWater(face.block) ? mesh.waterIndices : groups[static_cast<std::size_t>(bothSides ? kCutoutGroup : faceOf(quad.axis, face.sign))];
    pushQuadIndices(indices, base, face.ao, face.sky, face.block_light, face.sign);
}

BlockId safeBlock(const VoxelChunkSnapshot& snapshot, int x, int y, int z)
{
    constexpr int low = -1;
    constexpr int high = ChunkSize;
    if (x < low || x > high || y < low || y > high || z < low || z > high)
        return Air;
    return snapshot.get(x, y, z);
}

std::uint8_t snapOcclusion(float value)
{
    std::uint8_t best = kAoLevels[0];
    float bestDistance = 1.0e9f;
    for (const std::uint8_t level : kAoLevels) {
        const float distance = std::abs(float(level) - value);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = level;
        }
    }
    return best;
}

bool boxFaceHidden(const VoxelChunkSnapshot& snapshot,
                   const std::array<int, 3>& block,
                   const Box& box,
                   const BoxList& siblings,
                   int axis,
                   int sign)
{
    if (sameBoxFaceHidden(box, axis, sign, siblings))
        return true;
    const int plane = sign > 0 ? boxMax(box, axis) : boxMin(box, axis);
    if (plane != (sign > 0 ? 16 : 0))
        return false;
    std::array<int, 3> outside = block;
    outside[axis] += sign;
    const BlockId neighbor = safeBlock(snapshot, outside[0], outside[1], outside[2]);
    if (isSturdy(neighbor))
        return true;
    if (!isShaped(neighbor))
        return false;
    const BoxList neighborBoxes = shapeBoxes(neighbor, BoxKind::Visual, [&](int dx, int dy, int dz) {
        return safeBlock(snapshot, outside[0] + dx, outside[1] + dy, outside[2] + dz);
    });
    return faceCoveredBy(box, axis, sign, neighborBoxes);
}

void emitBoxFace(const VoxelChunkSnapshot& snapshot,
                 VoxelMeshData& mesh,
                 IndexGroups& groups,
                 const std::array<int, 3>& block,
                 BlockId id,
                 const Box& box,
                 int axis,
                 int sign)
{
    const int u = (axis + 1) % 3;
    const int v = (axis + 2) % 3;
    const int plane = sign > 0 ? boxMax(box, axis) : boxMin(box, axis);
    const bool boundary = plane == (sign > 0 ? 16 : 0);

    std::array<int, 3> sample = block;
    if (!boundary)
        sample[axis] -= sign;
    const FaceLight light = cornerLight(snapshot, sample, axis, sign);
    CornerAo ao{ kAoLevels[0], kAoLevels[0], kAoLevels[0], kAoLevels[0] };
    if (boundary)
        ao = cornerAmbientOcclusion(snapshot, block, axis, sign);
    const CornerDepth depth = boundary ? submergedDepth(snapshot, block, axis, sign) : CornerDepth{};

    const BlockDefinition& definition = blockDefinition(id);
    const BlockTile tile = axis == 1 ? (sign > 0 ? definition.top : definition.bottom) : definition.side;

    const std::array<std::array<int, 2>, 4> corners{ { { boxMin(box, u), boxMin(box, v) },
                                                       { boxMax(box, u), boxMin(box, v) },
                                                       { boxMax(box, u), boxMax(box, v) },
                                                       { boxMin(box, u), boxMax(box, v) } } };
    std::array<float, 3> n{};
    n[static_cast<std::size_t>(axis)] = float(sign);
    const Float3 normal{ n[0], n[1], n[2] };

    CornerAo packedAo{};
    CornerLight packedSky{};
    CornerLight packedBlock{};
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    for (std::size_t i = 0; i < 4; ++i) {
        const float fu = float(corners[i][0]) / 16.0f;
        const float fv = float(corners[i][1]) / 16.0f;
        const auto blend = [&](const auto& values) {
            return (1.0f - fu) * (1.0f - fv) * float(values[0]) + fu * (1.0f - fv) * float(values[1]) + fu * fv * float(values[2]) +
                   (1.0f - fu) * fv * float(values[3]);
        };
        packedAo[i] = snapOcclusion(blend(ao));
        packedSky[i] = static_cast<std::uint8_t>(std::lround(blend(light.sky)));
        packedBlock[i] = static_cast<std::uint8_t>(std::lround(blend(light.block)));

        std::array<float, 3> p{};
        p[static_cast<std::size_t>(axis)] = float(block[static_cast<std::size_t>(axis)]) + float(plane) / 16.0f;
        p[static_cast<std::size_t>(u)] = float(block[static_cast<std::size_t>(u)]) + fu;
        p[static_cast<std::size_t>(v)] = float(block[static_cast<std::size_t>(v)]) + fv;
        const float facing = float(sign);
        const Float2 uv = axis == 0   ? Float2{ -facing * p[2], -p[1] }
                          : axis == 1 ? Float2{ facing * p[2], -p[0] }
                                      : Float2{ facing * p[0], -p[1] };
        const std::uint8_t corner = static_cast<std::uint8_t>((i == 1 || i == 2 ? 1 : 0) | (i >= 2 ? 2 : 0));
        mesh.vertices.push_back({ { p[0], p[1], p[2] },
                                  normal,
                                  uv,
                                  static_cast<std::uint32_t>(tile),
                                  float(packedAo[i]) / 255.0f,
                                  packedSky[i],
                                  packedBlock[i],
                                  depth[i],
                                  corner });
    }
    std::vector<std::uint32_t>& indices = groups[static_cast<std::size_t>(definition.cutout ? kCutoutGroup : faceOf(axis, sign))];
    pushQuadIndices(indices, base, packedAo, packedSky, packedBlock, sign);
}

void emitLamp(VoxelMeshData& mesh, const std::array<int, 3>& block, BlockId id, const Box& body)
{
    const BlockShape shape = blockDefinition(id).shape;
    if (shape != BlockShape::Torch && shape != BlockShape::Lantern)
        return;
    const bool burning = shape == BlockShape::Torch;
    const float height = burning ? float(body.y1) : 0.5f * float(body.y0 + body.y1);
    mesh.lamps.push_back({ { float(block[0]) + float(body.x0 + body.x1) / 32.0f, float(block[1]) + height / 16.0f,
                             float(block[2]) + float(body.z0 + body.z1) / 32.0f },
                           burning });
}

void emitShapes(const VoxelChunkSnapshot& snapshot, VoxelMeshData& mesh, IndexGroups& groups)
{
    for (int y = 0; y < ChunkSize; ++y) {
        for (int z = 0; z < ChunkSize; ++z) {
            for (int x = 0; x < ChunkSize; ++x) {
                const BlockId id = snapshot.get(x, y, z);
                if (!isShaped(id))
                    continue;
                const BoxList boxes =
                    shapeBoxes(id, BoxKind::Visual, [&](int dx, int dy, int dz) { return safeBlock(snapshot, x + dx, y + dy, z + dz); });
                const std::array<int, 3> block{ x, y, z };
                if (boxes.begin() != boxes.end())
                    emitLamp(mesh, block, id, *boxes.begin());
                for (const Box& box : boxes) {
                    for (int axis = 0; axis < 3; ++axis) {
                        for (const int sign : { -1, 1 }) {
                            if (!boxFaceHidden(snapshot, block, box, boxes, axis, sign))
                                emitBoxFace(snapshot, mesh, groups, block, id, box, axis, sign);
                        }
                    }
                }
            }
        }
    }
}

void emitPlants(const VoxelChunkSnapshot& snapshot, VoxelMeshData& mesh, IndexGroups& groups)
{
    std::vector<std::uint32_t>& indices = groups[static_cast<std::size_t>(kPlantGroup)];
    for (int y = 0; y < ChunkSize; ++y) {
        for (int z = 0; z < ChunkSize; ++z) {
            for (int x = 0; x < ChunkSize; ++x) {
                const BlockId id = snapshot.get(x, y, z);
                if (!isPlant(id))
                    continue;
                const std::uint8_t packed = snapshot.lightAt(x, y, z);
                const int sky = packed == kUnknownLight ? MaxLight : skyLightOf(packed);
                const int block = packed == kUnknownLight ? 0 : blockLightOf(packed);
                const auto tile = static_cast<std::uint32_t>(blockDefinition(id).top);
                for (int plane = 0; plane < 2; ++plane) {
                    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
                    for (int corner = 0; corner < 4; ++corner) {
                        const int along = corner == 1 || corner == 2 ? 1 : 0;
                        const int up = corner >= 2 ? 1 : 0;
                        const Float3 position{ float(plane == 0 ? x + along : x + 1 - along), float(y + up), float(z + along) };
                        mesh.vertices.push_back({ position,
                                                  { 0.0f, plane == 0 ? 1.0f : -1.0f, 0.0f },
                                                  { float(along), -float(up) },
                                                  tile,
                                                  1.0f,
                                                  static_cast<std::uint8_t>((sky * 255 + MaxLight / 2) / MaxLight),
                                                  static_cast<std::uint8_t>((block * 255 + MaxLight / 2) / MaxLight),
                                                  0,
                                                  static_cast<std::uint8_t>(along | (up << 1)) });
                    }
                    for (const std::uint32_t corner : { 0u, 1u, 2u, 0u, 2u, 3u })
                        indices.push_back(base + corner);
                }
            }
        }
    }
}

void emitSlice(VoxelMeshData& mesh, IndexGroups& groups, std::array<Face, ChunkSize * ChunkSize>& mask, int axis, int plane)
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

            emitQuad(mesh, groups, face, { axis, plane, i, j, width, height });

            for (int row = 0; row < height; ++row)
                for (int column = 0; column < width; ++column)
                    at(i + column, j + row) = {};
            i += width;
        }
    }
}
}

VoxelMeshData GreedyMesher::build(const VoxelWorld& world, Int3 chunkCoord)
{
    return build(world.snapshotChunk(chunkCoord));
}

VoxelMeshData GreedyMesher::build(const VoxelChunkSnapshot& snapshot)
{
    VoxelMeshData mesh;
    if (!snapshot.hasCenterChunk)
        return mesh;
    mesh.visibility = computeFaceConnectivity(snapshot);
    IndexGroups groups;

    std::array<Face, ChunkSize * ChunkSize> mask{};
    std::array<Face, ChunkSize * ChunkSize> covered{};
    constexpr auto distance = [](int x, int y, int z) {
        return static_cast<std::ptrdiff_t>(VoxelChunkSnapshot::index(x, y, z)) -
               static_cast<std::ptrdiff_t>(VoxelChunkSnapshot::index(0, 0, 0));
    };
    constexpr std::array<std::ptrdiff_t, 3> stride{ distance(1, 0, 0), distance(0, 1, 0), distance(0, 0, 1) };
    for (int axis = 0; axis < 3; ++axis) {
        const int u = (axis + 1) % 3;
        const int v = (axis + 2) % 3;
        for (int slice = -1; slice < ChunkSize; ++slice) {
            std::size_t faces = 0;
            std::size_t coveredFaces = 0;
            const std::ptrdiff_t sliceStart = static_cast<std::ptrdiff_t>(VoxelChunkSnapshot::index(0, 0, 0)) + slice * stride[axis];
            for (int j = 0; j < ChunkSize; ++j) {
                for (int i = 0; i < ChunkSize; ++i) {
                    const auto lowerIndex = static_cast<std::size_t>(sliceStart + i * stride[u] + j * stride[v]);
                    if (snapshot.blocks[lowerIndex] == snapshot.blocks[lowerIndex + static_cast<std::size_t>(stride[axis])])
                        continue;
                    std::array<int, 3> lower{};
                    lower[axis] = slice;
                    lower[u] = i;
                    lower[v] = j;
                    if (axis == 1 && slice >= 0 && coversWater(snapshot, lower, slice)) {
                        covered[static_cast<std::size_t>(i + ChunkSize * j)] =
                            makeFace(snapshot, lower, snapshot.get(lower[0], lower[1], lower[2]), axis, 1);
                        ++coveredFaces;
                    }
                    const Face face = faceBetween(snapshot, axis, lower, slice);
                    if (face.block == Air)
                        continue;
                    mask[static_cast<std::size_t>(i + ChunkSize * j)] = face;
                    ++faces;
                }
            }
            if (faces > 0)
                emitSlice(mesh, groups, mask, axis, slice + 1);
            if (coveredFaces > 0)
                emitSlice(mesh, groups, covered, axis, slice + 1);
        }
    }

    emitPlants(snapshot, mesh, groups);
    emitShapes(snapshot, mesh, groups);

    std::size_t total = 0;
    for (const std::vector<std::uint32_t>& group : groups)
        total += group.size();
    mesh.indices.reserve(total);
    for (std::size_t group = 0; group < groups.size(); ++group) {
        mesh.groupStart[group] = static_cast<std::uint32_t>(mesh.indices.size());
        mesh.indices.insert(mesh.indices.end(), groups[group].begin(), groups[group].end());
    }
    mesh.groupStart[kFaceGroups] = static_cast<std::uint32_t>(mesh.indices.size());
    return mesh;
}
}
