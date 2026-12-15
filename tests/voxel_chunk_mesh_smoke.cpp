// These smoke tests use assert for both checks and setup; keep assertions
// active even when the project is configured as Release/RelWithDebInfo.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/BlockRegistry.hpp"
#include "engine/voxel/GreedyMesher.hpp"
#include "engine/voxel/StarterWorld.hpp"
#include "engine/voxel/VoxelWorld.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>

using namespace Engine::Voxel;

int main()
{
    const BlockRegistry blocks = BlockRegistry::makeDefault();
    VoxelWorld world;
    const StarterWorldStats stats = StarterWorldBuilder::build(world, blocks);

    std::size_t gpuMeshCount = 0;
    std::size_t totalVertices = 0;
    std::size_t totalIndices = 0;

    for (const Int3 coord : world.chunkCoordinates()) {
        const VoxelMeshData mesh = GreedyMesher::build(world, coord, blocks);
        if (mesh.empty())
            continue;

        ++gpuMeshCount;
        totalVertices += mesh.vertices.size();
        totalIndices += mesh.indices.size();

        assert(mesh.vertices.size() <= std::numeric_limits<std::uint32_t>::max());
        assert(mesh.indices.size() <= std::numeric_limits<std::uint32_t>::max());
        assert(mesh.indices.size() % 3 == 0);

        const float minX = float(coord.x * ChunkSize);
        const float minY = float(coord.y * ChunkSize);
        const float minZ = float(coord.z * ChunkSize);
        const float maxX = minX + float(ChunkSize);
        const float maxY = minY + float(ChunkSize);
        const float maxZ = minZ + float(ChunkSize);

        for (const std::uint32_t index : mesh.indices)
            assert(index < mesh.vertices.size());

        for (const VoxelVertex& v : mesh.vertices) {
            constexpr float eps = 1.0e-4f;
            assert(v.position.x >= minX - eps && v.position.x <= maxX + eps);
            assert(v.position.y >= minY - eps && v.position.y <= maxY + eps);
            assert(v.position.z >= minZ - eps && v.position.z <= maxZ + eps);
            const float n2 = v.normal.x * v.normal.x + v.normal.y * v.normal.y + v.normal.z * v.normal.z;
            assert(std::abs(n2 - 1.0f) < 1.0e-3f);
            assert(v.ambientOcclusion >= 0.65f && v.ambientOcclusion <= 1.0f);
        }
    }

    assert(gpuMeshCount > 1);
    assert(gpuMeshCount <= world.chunkCount());
    assert(totalVertices > 0 && totalIndices > 0);
    assert(stats.chunks == world.chunkCount());

    // Independent chunk meshing must not accidentally collapse into a single
    // world-sized mesh: at least several spatially distinct chunk coordinates
    // must produce separately indexable mesh payloads.
    std::cout << "Voxel chunk mesh smoke passed: sourceChunks=" << world.chunkCount() << " gpuMeshes=" << gpuMeshCount
              << " vertices=" << totalVertices << " triangles=" << totalIndices / 3 << '\n';
    return 0;
}
