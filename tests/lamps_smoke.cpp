#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/Lamps.hpp"
#include "engine/voxel/GreedyMesher.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

using namespace Engine;

namespace {
bool close(float a, float b)
{
    return std::abs(a - b) < 1.0e-4f;
}

void torchesAndLanternsReportWhereTheyBurn()
{
    Voxel::VoxelWorld world;
    world.setBlock(3, 4, 5, Voxel::Blocks::Torch);
    world.setBlock(9, 4, 5, Voxel::Blocks::Lantern);
    world.setBlock(12, 4, 5, Voxel::Blocks::Stone);
    world.setBlock(6, 4, 9, static_cast<Voxel::BlockId>(Voxel::Blocks::Torch + 1));
    const Voxel::VoxelMeshData mesh = Voxel::GreedyMesher::build(world, { 0, 0, 0 });
    assert(mesh.lamps.size() == 3);
    int floorTorches = 0;
    int wallTorches = 0;
    int lanterns = 0;
    for (const Voxel::LampSpot& lamp : mesh.lamps) {
        if (!lamp.burning) {
            ++lanterns;
            assert(close(lamp.position.x, 9.5f) && close(lamp.position.y, 4.25f) && close(lamp.position.z, 5.5f));
        } else if (close(lamp.position.x, 3.5f)) {
            ++floorTorches;
            assert(close(lamp.position.y, 4.625f) && close(lamp.position.z, 5.5f));
        } else {
            ++wallTorches;
            assert(close(lamp.position.y, 4.8125f) && lamp.position.z > 9.0f && lamp.position.z < 10.0f);
        }
    }
    assert(floorTorches == 1 && wallTorches == 1 && lanterns == 1);
}

void onlyTheNearestLampsCastLight()
{
    Render::LampSelection selection;
    const glm::vec3 eye{ 0.0f };
    for (int i = 40; i-- > 0;)
        selection.add({ .position = { 1.0f + float(i), 0.0f, 0.0f } }, eye);
    selection.add({ .position = { 0.0f, 500.0f, 0.0f } }, eye);
    selection.finish(1.0f);
    assert(selection.lampCount() > 0 && selection.lampCount() <= Render::kMaxLamps);
    float previous = 0.0f;
    for (std::uint32_t i = 0; i < selection.lampCount(); ++i) {
        assert(selection.spots()[i].x > previous);
        previous = selection.spots()[i].x;
    }
    const float brightest = selection.glow()[0].x;
    const float faintest = selection.glow()[selection.lampCount() - 1].x;
    assert(faintest < 0.5f * brightest);
    assert(selection.flames().size() == 40);
    assert(selection.flames().front().spot.x > selection.flames().back().spot.x);
}

void everyLampFadesBeforeItLeaves()
{
    Render::LampSelection selection;
    float previous = 0.0f;
    for (float distance = 40.0f; distance > 1.0f; distance -= 0.25f) {
        selection.clear();
        selection.add({ .position = { distance, 0.0f, 0.0f }, .burning = false }, glm::vec3(0.0f));
        selection.finish(0.0f);
        const float glow = selection.lampCount() > 0 ? selection.glow()[0].x : 0.0f;
        assert(std::abs(glow - previous) < 0.35f);
        previous = glow;
    }
    assert(previous > 3.0f);
}

void carriedLampsAreMarked()
{
    Render::LampSelection selection;
    selection.finish(0.0f);
    assert(selection.lampCount() == 0 && !selection.carried() && selection.flames().empty());
    selection.add({ .position = { 0.3f, 0.0f, 0.0f }, .carried = true, .carriedFlame = { 0.1f, 0.2f, 0.3f }, .carriedScale = 0.05f },
                  glm::vec3(0.0f));
    selection.finish(0.0f);
    assert(selection.lampCount() == 1 && selection.carried());
    assert(selection.spots()[0].w == 0.0f);
    assert(close(selection.flames()[0].spot.y, 0.2f) && close(selection.flames()[0].spot.w, 0.05f));
    selection.clear();
    selection.finish(0.0f);
    assert(!selection.carried() && selection.lampCount() == 0);
}

void flickerStaysGentle()
{
    for (int i = 0; i < 4000; ++i) {
        const float level = Render::lampFlicker(float(i % 17) / 17.0f, float(i) * 0.013f);
        assert(level > 0.75f && level < 1.05f);
    }
}
}

int main()
{
    torchesAndLanternsReportWhereTheyBurn();
    onlyTheNearestLampsCastLight();
    everyLampFadesBeforeItLeaves();
    carriedLampsAreMarked();
    flickerStaysGentle();
    std::cout << "Lamps are found, sorted and faded.\n";
}
