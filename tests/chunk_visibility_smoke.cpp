#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkVisibility.hpp"
#include "engine/voxel/GreedyMesher.hpp"
#include "engine/voxel/StarterWorld.hpp"
#include "engine/voxel/VoxelWorld.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
#include <vector>

using namespace Engine::Voxel;

namespace {
int floorDiv(int value, int divisor)
{
    int quotient = value / divisor;
    if ((value % divisor != 0) && ((value < 0) != (divisor < 0)))
        --quotient;
    return quotient;
}

Int3 chunkOf(int x, int y, int z)
{
    return { floorDiv(x, ChunkSize), floorDiv(y, ChunkSize), floorDiv(z, ChunkSize) };
}

template <class Block>
void fillChunk(VoxelWorld& world, Int3 coord, Block&& block)
{
    VoxelChunk& chunk = world.ensureChunk(coord);
    for (int y = 0; y < ChunkSize; ++y)
        for (int z = 0; z < ChunkSize; ++z)
            for (int x = 0; x < ChunkSize; ++x)
                chunk.set(x, y, z, block(x, y, z));
}

FaceConnectivity connectivityOf(const VoxelWorld& world, Int3 coord)
{
    return computeFaceConnectivity(world.snapshotChunk(coord));
}

constexpr int kMinusX = 0, kPlusX = 1, kMinusY = 2, kPlusY = 3, kMinusZ = 4, kPlusZ = 5;

void testConnectivity()
{
    std::uint32_t seen = 0;
    for (int a = 0; a < kChunkFaces; ++a)
        for (int b = a + 1; b < kChunkFaces; ++b) {
            const int bit = faceLinkBit(a, b);
            assert(bit >= 0 && bit < 15);
            assert(faceLinkBit(b, a) == bit);
            assert((seen & (1u << bit)) == 0);
            seen |= 1u << bit;
        }
    assert(seen == 0x7FFFu);
    assert(!facesConnected(kAllFacesConnected, 3, 3));

    VoxelWorld world;
    fillChunk(world, { 0, 0, 0 }, [](int, int, int) { return Air; });
    fillChunk(world, { 1, 0, 0 }, [](int, int, int) { return Blocks::Stone; });
    assert(connectivityOf(world, { 0, 0, 0 }) == kAllFacesConnected);
    assert(connectivityOf(world, { 1, 0, 0 }) == 0);
    assert(connectivityOf(world, { 5, 5, 5 }) == kAllFacesConnected);

    const auto tunnel = [](BlockId plug, int plugX) {
        return [plug, plugX](int x, int y, int z) -> BlockId {
            if (y == 8 && z == 8)
                return x == plugX ? plug : Air;
            return Blocks::Stone;
        };
    };
    fillChunk(world, { 2, 0, 0 }, tunnel(Air, -1));
    assert(connectivityOf(world, { 2, 0, 0 }) == (1u << faceLinkBit(kMinusX, kPlusX)));
    fillChunk(world, { 3, 0, 0 }, tunnel(Blocks::Stone, 5));
    assert(connectivityOf(world, { 3, 0, 0 }) == 0);
    fillChunk(world, { 4, 0, 0 }, tunnel(Blocks::Leaves, 5));
    assert(connectivityOf(world, { 4, 0, 0 }) == (1u << faceLinkBit(kMinusX, kPlusX)));
    fillChunk(world, { 5, 0, 0 }, tunnel(Blocks::Water, 5));
    assert(connectivityOf(world, { 5, 0, 0 }) == (1u << faceLinkBit(kMinusX, kPlusX)));

    fillChunk(world, { 6, 0, 0 }, [](int x, int y, int z) -> BlockId {
        const bool open = (y == 4 && z == 4 && x <= 4) || (x == 4 && y == 4 && z >= 4);
        return open ? Air : Blocks::Stone;
    });
    assert(connectivityOf(world, { 6, 0, 0 }) == (1u << faceLinkBit(kMinusX, kPlusZ)));
    fillChunk(world, { 7, 0, 0 }, [](int x, int, int) -> BlockId { return x == 8 ? Blocks::Stone : Air; });
    const FaceConnectivity split = connectivityOf(world, { 7, 0, 0 });
    assert(!facesConnected(split, kMinusX, kPlusX));
    assert(facesConnected(split, kMinusX, kPlusY) && facesConnected(split, kMinusX, kMinusZ));
    assert(facesConnected(split, kPlusX, kPlusY) && facesConnected(split, kPlusX, kPlusZ));
    assert(facesConnected(split, kPlusY, kMinusZ));
}

void testFaceGroups()
{
    VoxelWorld world;
    const StarterWorldStats stats = buildStarterWorld(world);
    (void)stats;
    std::size_t grouped = 0;
    std::size_t cutouts = 0;
    for (const Int3 coord : world.chunkCoordinates()) {
        const VoxelMeshData mesh = GreedyMesher::build(world, coord);
        assert(mesh.groupStart[0] == 0);
        assert(mesh.groupStart[kFaceGroups] == mesh.indices.size());
        for (int group = 0; group < kFaceGroups; ++group) {
            assert(mesh.groupStart[static_cast<std::size_t>(group)] <= mesh.groupStart[static_cast<std::size_t>(group) + 1]);
            assert((mesh.groupStart[static_cast<std::size_t>(group) + 1] - mesh.groupStart[static_cast<std::size_t>(group)]) % 3 == 0);
            for (std::uint32_t i = mesh.groupStart[static_cast<std::size_t>(group)];
                 i < mesh.groupStart[static_cast<std::size_t>(group) + 1]; ++i) {
                const VoxelVertex& vertex = mesh.vertices[mesh.indices[i]];
                if (group == kCutoutGroup) {
                    ++cutouts;
                    continue;
                }
                if (group == kPlantGroup)
                    continue;
                const int axis = group / 2;
                const float sign = group % 2 == 1 ? 1.0f : -1.0f;
                const std::array<float, 3> normal{ vertex.normal.x, vertex.normal.y, vertex.normal.z };
                for (int a = 0; a < 3; ++a)
                    assert(std::abs(normal[static_cast<std::size_t>(a)] - (a == axis ? sign : 0.0f)) < 1.0e-4f);
                ++grouped;
            }
        }
    }
    assert(grouped > 1000);
    std::cout << "face groups: " << grouped << " directional indices, " << cutouts << " cutout indices\n";

    VoxelWorld leaves;
    leaves.setBlock(0, 0, 0, Blocks::Leaves);
    const VoxelMeshData leafMesh = GreedyMesher::build(leaves, { 0, 0, 0 });
    assert(leafMesh.indices.size() == 36);
    assert(leafMesh.groupStart[kCutoutGroup] == 0 && leafMesh.groupStart[kFaceGroups] == 36);
    VoxelWorld stone;
    stone.setBlock(0, 0, 0, Blocks::Stone);
    const VoxelMeshData stoneMesh = GreedyMesher::build(stone, { 0, 0, 0 });
    for (int group = 0; group < kChunkFaces; ++group)
        assert(stoneMesh.groupStart[static_cast<std::size_t>(group) + 1] - stoneMesh.groupStart[static_cast<std::size_t>(group)] == 6);
    assert(stoneMesh.groupStart[kFaceGroups] - stoneMesh.groupStart[kCutoutGroup] == 0);
}

void testGraph()
{
    constexpr int kRadius = 6;
    ChunkVisibilityGraph graph(kRadius);
    const auto inside = [](Int3 c) { return c.x >= -kRadius && c.x <= kRadius && c.z >= -kRadius && c.z <= kRadius; };
    for (int x = -kRadius; x <= kRadius; ++x)
        for (int z = -kRadius; z <= kRadius; ++z)
            for (int y = WorldMinChunkY; y <= WorldMaxChunkY; ++y)
                graph.set({ x, y, z }, kAllFacesConnected);

    std::size_t count = graph.search({ 0, 4, 0 }, inside);
    assert(count == static_cast<std::size_t>((2 * kRadius + 1) * (2 * kRadius + 1) * (WorldMaxChunkY - WorldMinChunkY + 1)));
    assert(graph.reached({ 3, -4, -2 }) && graph.reached({ 0, 19, 6 }));
    assert(!graph.reached({ 7, 4, 0 }));

    for (int y = WorldMinChunkY; y <= WorldMaxChunkY; ++y)
        for (int z = -kRadius; z <= kRadius; ++z)
            graph.set({ 2, y, z }, 0);
    graph.search({ 0, 4, 0 }, inside);
    assert(graph.reached({ 1, 4, 0 }) && graph.reached({ 2, 4, 0 }));
    assert(!graph.reached({ 3, 4, 0 }) && !graph.reached({ 6, 10, 5 }));
    assert(graph.reached({ -6, 19, -6 }) && !graph.reached({ 3, 19, 0 }) && !graph.reached({ 3, -4, 0 }));

    graph.set({ 2, 4, 0 }, static_cast<FaceConnectivity>(1u << faceLinkBit(kMinusX, kPlusX)));
    graph.search({ 0, 4, 0 }, inside);
    assert(graph.reached({ 3, 4, 0 }));
    assert(graph.reached({ 3, 4, 3 }));
    for (int y = WorldMinChunkY; y <= WorldMaxChunkY; ++y)
        for (int z = -kRadius; z <= kRadius; ++z)
            graph.set({ 4, y, z }, 0);
    graph.search({ 0, 4, 0 }, inside);
    assert(graph.reached({ 3, 4, 0 }) && graph.reached({ 4, 4, 0 }) && !graph.reached({ 5, 4, 0 }));

    graph.set({ 2, 4, 0 }, static_cast<FaceConnectivity>(1u << faceLinkBit(kMinusX, kPlusZ)));
    graph.search({ 0, 4, 0 }, inside);
    assert(!graph.reached({ 3, 4, 0 }) && graph.reached({ 2, 4, 1 }));

    graph.erase({ 2, 4, 0 });
    assert(!graph.known({ 2, 4, 0 }) && graph.connectivity({ 2, 4, 0 }) == kAllFacesConnected);
    graph.set({ 0, 4, 0 }, 0);
    graph.search({ 0, 4, 0 }, inside);
    assert(graph.reached({ 1, 4, 0 }) && graph.reached({ 0, 5, 0 }));
}

void testRaysAreNeverCulled(unsigned solidPercent, std::uint32_t seed, std::size_t minCulledTrials)
{
    constexpr int kRadius = 3;
    constexpr int kLayers = 4;
    VoxelWorld world;
    std::mt19937 random(seed);
    for (int cy = 0; cy < kLayers; ++cy)
        for (int cz = -kRadius; cz <= kRadius; ++cz)
            for (int cx = -kRadius; cx <= kRadius; ++cx) {
                const Int3 coord{ cx, cy, cz };
                const unsigned pick = random() % 100;
                const int kind = pick < solidPercent ? 0 : 1 + int(random() % 4);
                const int faceA = int(random() % 6);
                int faceB = int(random() % 6);
                if (faceB == faceA)
                    faceB = (faceA + 2) % 6;
                std::array<std::uint8_t, 64> holes{};
                for (std::uint8_t& hole : holes)
                    hole = random() % 100 < 45 ? 1 : 0;
                const auto armOpen = [](int face, int x, int y, int z) {
                    const std::array<int, 3> p{ x, y, z };
                    const int axis = face / 2;
                    const bool towardsHigh = face % 2 == 1;
                    for (int a = 0; a < 3; ++a)
                        if (a != axis && (p[static_cast<std::size_t>(a)] < 7 || p[static_cast<std::size_t>(a)] > 9))
                            return false;
                    return towardsHigh ? p[static_cast<std::size_t>(axis)] >= 7 : p[static_cast<std::size_t>(axis)] <= 9;
                };
                fillChunk(world, coord, [&](int x, int y, int z) -> BlockId {
                    bool open = false;
                    if (kind == 1)
                        open = true;
                    else if (kind == 2)
                        open = armOpen(faceA, x, y, z) || armOpen(faceA ^ 1, x, y, z);
                    else if (kind == 3)
                        open = armOpen(faceA, x, y, z) || armOpen(faceB, x, y, z);
                    else if (kind == 4)
                        open = holes[static_cast<std::size_t>((x / 4) + 4 * ((y / 4) + 4 * (z / 4)))] != 0;
                    if (!open)
                        return Blocks::Stone;
                    const int wx = cx * ChunkSize + x;
                    const int wy = cy * ChunkSize + y;
                    const int wz = cz * ChunkSize + z;
                    return (wx / 4 + wz / 4 + wy / 4) % 7 == 0 ? Blocks::Leaves : Air;
                });
            }

    ChunkVisibilityGraph graph(kRadius);
    for (int cy = 0; cy < kLayers; ++cy)
        for (int cz = -kRadius; cz <= kRadius; ++cz)
            for (int cx = -kRadius; cx <= kRadius; ++cx) {
                const Int3 coord{ cx, cy, cz };
                const VoxelMeshData mesh = GreedyMesher::build(world, coord);
                graph.set(coord, mesh.visibility);
                assert(mesh.visibility == connectivityOf(world, coord));
            }
    const auto inside = [&](Int3 c) {
        return c.x >= -kRadius && c.x <= kRadius && c.z >= -kRadius && c.z <= kRadius && c.y >= 0 && c.y < kLayers;
    };

    const auto opaqueAt = [&](int x, int y, int z) { return blockDefinition(world.getBlock(x, y, z)).occludesFaces; };

    std::size_t rays = 0;
    std::size_t chunkChecks = 0;
    std::size_t culledSomewhere = 0;
    std::size_t totalChunks = 0;
    std::size_t totalReached = 0;
    for (int trial = 0; trial < 60; ++trial) {
        int sx = 0, sy = 0, sz = 0;
        do {
            sx = int(random() % (ChunkSize * (2 * kRadius + 1))) - kRadius * ChunkSize;
            sy = int(random() % (ChunkSize * kLayers));
            sz = int(random() % (ChunkSize * (2 * kRadius + 1))) - kRadius * ChunkSize;
        } while (opaqueAt(sx, sy, sz));
        const Int3 start = chunkOf(sx, sy, sz);
        const std::size_t reachedCount = graph.search(start, inside);
        totalReached += reachedCount;
        totalChunks += static_cast<std::size_t>((2 * kRadius + 1) * (2 * kRadius + 1) * kLayers);
        if (reachedCount < static_cast<std::size_t>((2 * kRadius + 1) * (2 * kRadius + 1) * kLayers))
            ++culledSomewhere;

        for (int r = 0; r < 400; ++r) {
            double dx = 0, dy = 0, dz = 0, length = 0;
            do {
                dx = double(int(random() % 2001) - 1000);
                dy = double(int(random() % 2001) - 1000);
                dz = double(int(random() % 2001) - 1000);
                length = std::sqrt(dx * dx + dy * dy + dz * dz);
            } while (length < 1.0);
            dx /= length;
            dy /= length;
            dz /= length;
            const double ox = sx + 0.5 + (double(random() % 1000) / 1000.0 - 0.5) * 0.9;
            const double oy = sy + 0.5 + (double(random() % 1000) / 1000.0 - 0.5) * 0.9;
            const double oz = sz + 0.5 + (double(random() % 1000) / 1000.0 - 0.5) * 0.9;

            int bx = int(std::floor(ox)), by = int(std::floor(oy)), bz = int(std::floor(oz));
            const int stepX = dx > 0 ? 1 : -1, stepY = dy > 0 ? 1 : -1, stepZ = dz > 0 ? 1 : -1;
            const auto nextBoundary = [](double position, int block, int step) {
                return step > 0 ? double(block + 1) - position : position - double(block);
            };
            const auto toNext = [&](double position, int block, int step, double direction) {
                return std::abs(direction) < 1e-12 ? 1e30 : nextBoundary(position, block, step) / std::abs(direction);
            };
            double tMaxX = toNext(ox, bx, stepX, dx), tMaxY = toNext(oy, by, stepY, dy), tMaxZ = toNext(oz, bz, stepZ, dz);
            const double tDeltaX = std::abs(dx) < 1e-12 ? 1e30 : 1.0 / std::abs(dx);
            const double tDeltaY = std::abs(dy) < 1e-12 ? 1e30 : 1.0 / std::abs(dy);
            const double tDeltaZ = std::abs(dz) < 1e-12 ? 1e30 : 1.0 / std::abs(dz);
            ++rays;
            for (int steps = 0; steps < 400; ++steps) {
                const Int3 chunk = chunkOf(bx, by, bz);
                if (!inside(chunk))
                    break;
                ++chunkChecks;
                if (!graph.reached(chunk)) {
                    std::cerr << "chunk (" << chunk.x << ", " << chunk.y << ", " << chunk.z << ") is on a line of sight from (" << sx
                              << ", " << sy << ", " << sz << ") but was culled\n";
                    assert(false);
                }
                if (opaqueAt(bx, by, bz))
                    break;
                if (tMaxX < tMaxY && tMaxX < tMaxZ) {
                    bx += stepX;
                    tMaxX += tDeltaX;
                } else if (tMaxY < tMaxZ) {
                    by += stepY;
                    tMaxY += tDeltaY;
                } else {
                    bz += stepZ;
                    tMaxZ += tDeltaZ;
                }
            }
        }
    }
    std::cout << solidPercent << "% rock, trials that culled something: " << culledSomewhere << "/60, ";
    std::cout.flush();
    assert(culledSomewhere >= minCulledTrials);
    std::cout << "rays: " << rays << ", chunk checks: " << chunkChecks
              << ", chunks reached on average: " << (100 * totalReached / totalChunks) << "%\n";
}
}

int main()
{
    testConnectivity();
    testFaceGroups();
    testGraph();
    testRaysAreNeverCulled(35, 2024, 0);
    testRaysAreNeverCulled(55, 7, 10);
    testRaysAreNeverCulled(70, 99, 20);
    testRaysAreNeverCulled(85, 5, 20);
    std::cout << "chunk_visibility_smoke ok\n";
    return 0;
}
