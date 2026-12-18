// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/GreedyMesher.hpp"
#include "engine/voxel/PackedVertex.hpp"
#include "engine/voxel/StarterWorld.hpp"
#include "engine/voxel/VoxelWorld.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>

using namespace Engine::Voxel;

namespace {

template <typename Function>
bool throwsLogicError(Function&& function)
{
    try {
        function();
    } catch (const std::logic_error&) {
        return true;
    }
    return false;
}

bool wholeNumber(float value)
{
    return std::abs(value - std::round(value)) < 1.0e-6f;
}

}  // namespace

int main()
{
    // Every combination the format allows survives a round trip.
    {
        std::mt19937 random(7);
        for (int i = 0; i < 20000; ++i) {
            VoxelVertex vertex;
            vertex.position = { float(random() % 17), float(random() % 17), float(random() % 17) };
            const int axis = int(random() % 3);
            const float sign = (random() & 1) ? 1.0f : -1.0f;
            vertex.normal = { axis == 0 ? sign : 0.0f, axis == 1 ? sign : 0.0f, axis == 2 ? sign : 0.0f };
            vertex.textureTile = random() % 256;
            vertex.ambientOcclusion = float(random() % 256) / 255.0f;
            vertex.skyLight = static_cast<std::uint8_t>(random() % 256);
            vertex.blockLight = static_cast<std::uint8_t>(random() % 256);
            vertex.waterDepth = static_cast<std::uint8_t>(random() % 256);

            const VoxelVertex back = unpackVertex(packVertex(vertex));
            assert(back.position.x == vertex.position.x && back.position.y == vertex.position.y && back.position.z == vertex.position.z);
            assert(back.normal.x == vertex.normal.x && back.normal.y == vertex.normal.y && back.normal.z == vertex.normal.z);
            assert(back.textureTile == vertex.textureTile && back.ambientOcclusion == vertex.ambientOcclusion);
            assert(back.skyLight == vertex.skyLight && back.blockLight == vertex.blockLight);
            assert(back.waterDepth == vertex.waterDepth);
        }
    }

    // All atlas entries (including the new ARKVION tiles above 63) survive packing.
    for (std::uint32_t tile = 0; tile < 72; ++tile) {
        VoxelVertex vertex;
        vertex.normal = { 0.0f, 1.0f, 0.0f };
        vertex.textureTile = tile;
        const VoxelVertex back = unpackVertex(packVertex(vertex));
        assert(back.textureTile == tile);
    }

    // What does not fit is refused instead of being stored wrongly.
    {
        VoxelVertex vertex;
        vertex.normal = { 0.0f, 1.0f, 0.0f };
        VoxelVertex bad = vertex;
        bad.position = { 0.5f, 0.0f, 0.0f };
        assert(throwsLogicError([&] { packVertex(bad); }));
        bad = vertex;
        bad.position = { 32.0f, 0.0f, 0.0f };
        assert(throwsLogicError([&] { packVertex(bad); }));
        bad = vertex;
        bad.position = { -1.0f, 0.0f, 0.0f };
        assert(throwsLogicError([&] { packVertex(bad); }));
        bad = vertex;
        bad.normal = { 0.7f, 0.7f, 0.0f };
        assert(throwsLogicError([&] { packVertex(bad); }));
        bad = vertex;
        bad.normal = { 0.0f, 0.0f, 0.0f };
        assert(throwsLogicError([&] { packVertex(bad); }));
        bad = vertex;
        bad.textureTile = 256;
        assert(throwsLogicError([&] { packVertex(bad); }));
        bad = vertex;
        bad.ambientOcclusion = 0.5004f;
        assert(throwsLogicError([&] { packVertex(bad); }));
        assert(!throwsLogicError([&] { packVertex(vertex); }));
    }

    // Everything the mesher makes for the starter world packs, comes back identical,
    // and the texture coordinate the shaders derive from the position differs from
    // the mesher's only by whole blocks (tiles repeat every block).
    {
        VoxelWorld world;
        buildStarterWorld(world);
        std::size_t vertices = 0;
        for (const Int3 coord : world.chunkCoordinates()) {
            const VoxelMeshData mesh = GreedyMesher::build(world, coord);
            for (const VoxelVertex& original : mesh.vertices) {
                const VoxelVertex back = unpackVertex(packVertex(original));
                assert(back.position.x == original.position.x && back.position.y == original.position.y &&
                       back.position.z == original.position.z);
                assert(back.normal.x == original.normal.x && back.normal.y == original.normal.y && back.normal.z == original.normal.z);
                assert(back.textureTile == original.textureTile && back.ambientOcclusion == original.ambientOcclusion);
                assert(back.skyLight == original.skyLight && back.blockLight == original.blockLight);
                assert(back.waterDepth == original.waterDepth);
                assert(wholeNumber(back.uv.x - original.uv.x) && wholeNumber(back.uv.y - original.uv.y));
                ++vertices;
            }
        }
        assert(vertices > 1000);
        std::cout << "Packed " << vertices << " mesh vertices\n";
    }

    std::cout << "Packed vertex smoke passed\n";
    return 0;
}
