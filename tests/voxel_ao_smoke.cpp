#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/BlockRegistry.hpp"
#include "engine/voxel/GreedyMesher.hpp"
#include "engine/voxel/VoxelAoPolicy.hpp"
#include "engine/voxel/VoxelWorld.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <iostream>

using namespace Engine::Voxel;

int main()
{
    const BlockRegistry blocks = BlockRegistry::makeDefault();
    VoxelWorld world;

    // Target block: the top face remains visible. Two blocks placed just above
    // and around one corner should darken only that corner, not the whole face.
    world.setBlock(0, 0, 0, BlockRegistry::Grass);
    world.setBlock(0, 1, -1, BlockRegistry::Stone);
    world.setBlock(-1, 1, 0, BlockRegistry::Stone);

    const VoxelMeshData mesh = GreedyMesher::build(world, { 0, 0, 0 }, blocks);
    assert(!mesh.empty());

    float minimumTopAo = 1.0f;
    float maximumTopAo = 0.0f;
    std::size_t targetTopVertices = 0;
    for (const VoxelVertex& vertex : mesh.vertices) {
        if (vertex.normal.y < 0.99f || std::abs(vertex.position.y - 1.0f) > 1.0e-4f)
            continue;
        if (vertex.position.x < -1.0e-4f || vertex.position.x > 1.0001f || vertex.position.z < -1.0e-4f || vertex.position.z > 1.0001f)
            continue;
        minimumTopAo = std::min(minimumTopAo, vertex.ambientOcclusion);
        maximumTopAo = std::max(maximumTopAo, vertex.ambientOcclusion);
        ++targetTopVertices;
    }

    assert(targetTopVertices == 4);
    assert(minimumTopAo < 0.90f);
    assert(maximumTopAo > 0.99f);
    assert(maximumTopAo - minimumTopAo > 0.15f);

    // Every emitted AO value remains one of the four calibrated levels. This
    // protects the four individual corner samples from accidental averaging.
    for (const VoxelVertex& vertex : mesh.vertices) {
        assert(vertex.ambientOcclusion >= kVoxelAoMinimumVisibility - 1.0e-4f);
        assert(vertex.ambientOcclusion <= 1.0f);
        const int quantizedByte = static_cast<int>(std::lround(vertex.ambientOcclusion * 255.0f));
        bool isQuantizedLevel = false;
        for (const std::uint8_t level : kVoxelAoQuantizedLevels)
            isQuantizedLevel = isQuantizedLevel || quantizedByte == int(level);
        assert(isQuantizedLevel);
    }

    // All generated triangles retain the authored face winding after the AO
    // diagonal-selection optimization.
    for (std::size_t index = 0; index + 2 < mesh.indices.size(); index += 3) {
        const VoxelVertex& a = mesh.vertices[mesh.indices[index + 0]];
        const VoxelVertex& b = mesh.vertices[mesh.indices[index + 1]];
        const VoxelVertex& c = mesh.vertices[mesh.indices[index + 2]];
        const Float3 ab{ b.position.x - a.position.x, b.position.y - a.position.y, b.position.z - a.position.z };
        const Float3 ac{ c.position.x - a.position.x, c.position.y - a.position.y, c.position.z - a.position.z };
        const Float3 face{ ab.y * ac.z - ab.z * ac.y, ab.z * ac.x - ab.x * ac.z, ab.x * ac.y - ab.y * ac.x };
        const float facing = face.x * a.normal.x + face.y * a.normal.y + face.z * a.normal.z;
        assert(facing > 0.0f);
    }

    std::cout << "Voxel AO smoke passed: targetTopVertices=" << targetTopVertices << " minAO=" << minimumTopAo << " maxAO=" << maximumTopAo
              << '\n';
    return 0;
}
