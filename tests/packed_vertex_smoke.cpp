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
            // Heights go in sixteenths of a block, for the surface of water.
            vertex.position = { float(random() % 17), float(random() % 273) / 16.0f, float(random() % 17) };
            const int axis = int(random() % 3);
            const float sign = (random() & 1) ? 1.0f : -1.0f;
            vertex.normal = { axis == 0 ? sign : 0.0f, axis == 1 ? sign : 0.0f, axis == 2 ? sign : 0.0f };
            vertex.textureTile = random() % 256;
            vertex.ambientOcclusion = float(random() % 256) / 255.0f;
            vertex.skyLight = static_cast<std::uint8_t>(random() % 256);
            vertex.blockLight = static_cast<std::uint8_t>(random() % 256);
            vertex.waterDepth = static_cast<std::uint8_t>(random() % 256);
            vertex.corner = static_cast<std::uint8_t>(random() % 4);

            const VoxelVertex back = unpackVertex(packVertex(vertex));
            assert(back.position.x == vertex.position.x && back.position.y == vertex.position.y && back.position.z == vertex.position.z);
            assert(back.normal.x == vertex.normal.x && back.normal.y == vertex.normal.y && back.normal.z == vertex.normal.z);
            assert(back.textureTile == vertex.textureTile && back.ambientOcclusion == vertex.ambientOcclusion);
            assert(back.skyLight == vertex.skyLight && back.blockLight == vertex.blockLight);
            assert(back.waterDepth == vertex.waterDepth);
            assert(back.corner == vertex.corner);
        }
    }

    // All ARKVION atlas materials (including indices above 63) survive packing alongside fractional water heights.
    for (std::uint32_t tile = 0; tile <= 68; ++tile) {
        VoxelVertex vertex;
        vertex.position = { 2.0f, 4.5f, 6.0f };
        vertex.normal = { 0.0f, 1.0f, 0.0f };
        vertex.textureTile = tile;
        const VoxelVertex back = unpackVertex(packVertex(vertex));
        assert(back.textureTile == tile);
        assert(back.position.y == vertex.position.y);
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
        bad = vertex;
        bad.corner = 4;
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
        std::size_t loweredVertices = 0;
        std::size_t quadsWithCorners = 0;
        for (const Int3 coord : world.chunkCoordinates()) {
            const VoxelMeshData mesh = GreedyMesher::build(world, coord);
            // The four vertices of a quad carry the four corners, and a corner that is "far" along an axis
            // lies further along it than one that is not (the vertex shader grows the quad by that rule).
            assert(mesh.vertices.size() % 4 == 0);
            for (std::size_t first = 0; first + 3 < mesh.vertices.size(); first += 4) {
                const VoxelVertex* quad = &mesh.vertices[first];
                const float normal[3] = { quad[0].normal.x, quad[0].normal.y, quad[0].normal.z };
                const int axis = normal[0] != 0.0f ? 0 : (normal[1] != 0.0f ? 1 : 2);
                const auto at = [&](int corner, int a) {
                    const Float3 p = quad[corner].position;
                    return a == 0 ? p.x : (a == 1 ? p.y : p.z);
                };
                bool whole = true;
                int seen = 0;
                for (int i = 0; i < 4; ++i) {
                    whole = whole && wholeNumber(quad[i].position.y);
                    seen |= 1 << quad[i].corner;
                }
                assert(seen == 0xF);
                if (!whole)
                    continue;
                for (int i = 0; i < 4; ++i) {
                    for (int j = 0; j < 4; ++j) {
                        for (int bit = 0; bit < 2; ++bit) {
                            const int along = (axis + 1 + bit) % 3;
                            const bool iFar = ((quad[i].corner >> bit) & 1) != 0;
                            const bool jFar = ((quad[j].corner >> bit) & 1) != 0;
                            if (iFar && !jFar)
                                assert(at(i, along) > at(j, along));
                        }
                    }
                }
                ++quadsWithCorners;
            }
            for (const VoxelVertex& original : mesh.vertices) {
                const VoxelVertex back = unpackVertex(packVertex(original));
                assert(back.position.x == original.position.x && back.position.y == original.position.y &&
                       back.position.z == original.position.z);
                assert(back.normal.x == original.normal.x && back.normal.y == original.normal.y && back.normal.z == original.normal.z);
                assert(back.textureTile == original.textureTile && back.ambientOcclusion == original.ambientOcclusion);
                assert(back.skyLight == original.skyLight && back.blockLight == original.blockLight);
                assert(back.waterDepth == original.waterDepth && back.corner == original.corner);
                // The mesher's coordinates start at the corner of the quad; where water is lowered the shader's
                // follow the lowered height, which the mesher does not repeat.
                if (wholeNumber(original.position.y)) {
                    assert(wholeNumber(back.uv.x - original.uv.x) && wholeNumber(back.uv.y - original.uv.y));
                } else {
                    ++loweredVertices;
                }
                ++vertices;
            }
        }
        assert(vertices > 1000);
        assert(quadsWithCorners > 100);
        // The starter world has water, so some vertices stand at a sixteenth.
        assert(loweredVertices > 0);
        std::cout << "Packed " << vertices << " mesh vertices\n";
    }

    std::cout << "Packed vertex smoke passed\n";
    return 0;
}
