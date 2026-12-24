#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/BlockPlacement.hpp"
#include "engine/voxel/GravityBlocks.hpp"
#include "game/BlockSounds.hpp"
#include "game/Soundscape.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

using namespace Game;
using namespace Engine::Voxel;
using Engine::Audio::SoundMaterial;

namespace {
constexpr int kX = 5;
constexpr int kY = 170;
constexpr int kZ = 6;

BlockId named(std::string_view name)
{
    return detail::idOfName(name);
}

void testMaterials()
{
    assert(soundMaterialOf(Blocks::Grass) == SoundMaterial::Grass);
    assert(soundMaterialOf(Blocks::Dirt) == SoundMaterial::Soil);
    assert(soundMaterialOf(Blocks::Gravel) == SoundMaterial::Gravel);
    assert(soundMaterialOf(Blocks::Sand) == SoundMaterial::Sand);
    assert(soundMaterialOf(Blocks::SnowyGrass) == SoundMaterial::Snow);
    assert(soundMaterialOf(Blocks::Leaves) == SoundMaterial::Leaves);
    assert(soundMaterialOf(Blocks::Poppy) == SoundMaterial::Leaves);
    assert(soundMaterialOf(Blocks::Glass) == SoundMaterial::Glass);
    assert(soundMaterialOf(Blocks::GlassPane) == SoundMaterial::Glass);
    assert(soundMaterialOf(Blocks::WhiteWool) == SoundMaterial::Cloth);
    for (const std::string_view wood : { "wood", "oak_planks", "birch_planks", "acacia_log", "stripped_oak_log", "bookshelf" })
        assert(soundMaterialOf(named(wood)) == SoundMaterial::Wood);
    for (const std::string_view stone : { "stone", "stone_bricks", "coal_ore", "plaster", "white_concrete", "painted_red_terracotta" })
        assert(soundMaterialOf(named(stone)) == SoundMaterial::Stone);
    for (const std::string_view metal : { "iron_block", "gold_block", "copper_block", "cut_copper" })
        assert(soundMaterialOf(named(metal)) == SoundMaterial::Metal);
    for (std::size_t id = 1; id < detail::kBlockCount; ++id) {
        const BlockDefinition& block = blockDefinition(static_cast<BlockId>(id));
        const SoundMaterial expected = soundMaterialOf(block.item);
        assert(soundMaterialOf(static_cast<BlockId>(id)) == expected);
        if (block.shape == BlockShape::Door || block.shape == BlockShape::Ladder || block.shape == BlockShape::Fence ||
            block.shape == BlockShape::Chest || block.shape == BlockShape::Torch)
            assert(expected == SoundMaterial::Wood);
        if (block.shape == BlockShape::Lantern)
            assert(expected == SoundMaterial::Metal);
        if (block.shape == BlockShape::Carpet || block.shape == BlockShape::Banner)
            assert(expected == SoundMaterial::Cloth);
    }
}

int count(const std::vector<MovementEvent>& events, Movement kind)
{
    return static_cast<int>(std::ranges::count(events, kind, &MovementEvent::kind));
}

std::vector<MovementEvent> walkFor(Stride& stride, float seconds, float frame, const Motion& motion)
{
    std::vector<MovementEvent> all;
    for (float t = 0.0f; t < seconds; t += frame) {
        stride.update(frame, motion);
        all.insert(all.end(), stride.events().begin(), stride.events().end());
    }
    return all;
}

void testStride()
{
    const Motion walk{ .horizontalSpeed = 4.3f, .grounded = true };
    for (const float frame : { 1.0f / 400.0f, 1.0f / 60.0f, 1.0f / 20.0f }) {
        Stride stride;
        const std::vector<MovementEvent> events = walkFor(stride, 10.0f, frame, walk);
        assert(std::abs(count(events, Movement::Step) - 20) <= 1 &&
               events.size() == static_cast<std::size_t>(count(events, Movement::Step)));
    }
    {
        Stride stride;
        const int sneaking = count(walkFor(stride, 10.0f, 0.01f, { .horizontalSpeed = 1.3f, .grounded = true }), Movement::Step);
        const int sprinting = count(walkFor(stride, 10.0f, 0.01f, { .horizontalSpeed = 5.6f, .grounded = true }), Movement::Step);
        assert(sneaking >= 7 && sneaking <= 12 && sprinting >= 22 && sprinting <= 28);
        assert(walkFor(stride, 5.0f, 0.01f, { .grounded = true }).empty());
        assert(walkFor(stride, 5.0f, 0.01f, { .horizontalSpeed = 11.0f, .flying = true }).empty());
        assert(glm::length(stride.viewOffset()) < 1.0e-4f);
    }
    {
        Stride stride;
        walkFor(stride, 0.1f, 0.01f, { .grounded = true });
        assert(count(walkFor(stride, 0.1f, 0.01f, { .verticalSpeed = 7.0f }), Movement::Jump) == 1);
        assert(walkFor(stride, 0.2f, 0.01f, { .verticalSpeed = -8.0f }).empty());
        const std::vector<MovementEvent> landing = walkFor(stride, 0.1f, 0.01f, { .grounded = true });
        assert(landing.size() == 1 && landing[0].kind == Movement::Land && landing[0].strength > 0.3f && landing[0].strength < 0.5f);
        walkFor(stride, 0.1f, 0.01f, { .verticalSpeed = -2.0f });
        assert(walkFor(stride, 0.1f, 0.01f, { .grounded = true }).empty());
    }
    {
        Stride stride;
        walkFor(stride, 1.0f, 0.01f, { .verticalSpeed = -20.0f });
        const std::vector<MovementEvent> dive = walkFor(stride, 0.05f, 0.01f, { .verticalSpeed = -3.0f, .inWater = true });
        assert(dive.size() == 1 && dive[0].kind == Movement::EnterWater && dive[0].strength == 1.0f);
        assert(count(walkFor(stride, 10.0f, 0.01f, { .horizontalSpeed = 2.6f, .inWater = true }), Movement::Swim) >= 9);
        assert(count(walkFor(stride, 10.0f, 0.01f, { .horizontalSpeed = 2.0f, .grounded = true, .inWater = true }), Movement::Wade) >= 8);
        assert(count(walkFor(stride, 0.05f, 0.01f, { .grounded = true }), Movement::LeaveWater) == 1);
        const int rungs = count(walkFor(stride, 4.0f, 0.01f, { .verticalSpeed = 2.4f, .climbing = true }), Movement::Climb);
        assert(rungs >= 9 && rungs <= 11);
    }
}

void build(ChunkManager& world, int size, BlockId wall)
{
    std::vector<PlacedBlock> blocks;
    for (int x = 0; x < size; ++x)
        for (int y = 0; y < size; ++y)
            for (int z = 0; z < size; ++z)
                if (x == 0 || y == 0 || z == 0 || x == size - 1 || y == size - 1 || z == size - 1)
                    blocks.push_back({ { kX + x, kY + y, kZ + z }, wall });
    assert(world.setBlocks(blocks));
}

void testRooms(ChunkManager& world)
{
    const glm::dvec3 centre(kX + 4.5, kY + 2.6, kZ + 4.5);
    const auto sense = [&] { return world.read([&](BlockView& blocks) { return senseRoom(blocks, centre); }); };

    const Room sky = sense();
    assert(sky.openSky > 0.99f && sky.cover == 0.0f && sky.echo() < 0.05f && sky.weatherThroughRoof() == 1.0f);

    build(world, 9, Blocks::Stone);
    const Room hall = sense();
    assert(hall.enclosure > 0.99f && hall.openSky < 0.01f && hall.cover == 1.0f && hall.size > 2.0f && hall.size < 6.0f);
    assert(hall.echo() > 0.4f && hall.echoSeconds() > 0.5f && hall.weatherThroughRoof() == 1.0f);

    build(world, 9, Blocks::WhiteWool);
    const Room soft = sense();
    assert(soft.echo() < 0.6f * hall.echo() && soft.echoSeconds() < 0.6f * hall.echoSeconds());
    assert(blend(sky, hall, 0.0f).enclosure == sky.enclosure && blend(sky, hall, 1.0f).enclosure == hall.enclosure);
}

void testSoundscape(ChunkManager& world)
{
    const auto bank = std::make_unique<Engine::Audio::SoundBank>();
    const auto mixer = std::make_unique<Engine::Audio::Mixer>(bank->loops());
    Soundscape scape(*bank, *mixer, { 1.0f, 1.0f });

    Engine::Render::WeatherState weather;
    Hearing hearing;
    hearing.feet = { kX + 4.5, kY + 1.0, kZ + 4.5 };
    hearing.ears.position = hearing.feet + glm::dvec3(0.0, 1.62, 0.0);
    std::vector<float> heard(960);
    const auto listen = [&](float seconds) {
        float peak = 0.0f;
        for (float t = 0.0f; t < seconds; t += 0.01f) {
            scape.update(0.01f, hearing, weather, world);
            mixer->mix(heard.data(), heard.size() / 2);
            for (const float sample : heard)
                peak = std::max(peak, std::abs(sample));
        }
        return peak;
    };
    listen(3.0f);
    assert(mixer->activeVoices() == 0);
    assert(world.read([&](BlockView& blocks) { return groundUnder(blocks, hearing.feet); }) == Blocks::WhiteWool);
    assert(world.read([&](BlockView& blocks) { return groundUnder(blocks, hearing.feet + glm::dvec3(0.0, 3.0, 0.0)); }) == Air);

    const auto voicesAfter = [&](const auto& act) {
        listen(3.0f);
        act();
        listen(0.015f);
        return mixer->activeVoices();
    };
    const Int3 cell{ kX + 3, kY + 1, kZ + 3 };
    const auto change = [&](BlockId before, BlockId after) {
        const BlockChange one{ cell, before, after };
        return voicesAfter([&] { scape.blocksChanged({ &one, 1 }); });
    };
    assert(change(Air, Blocks::Stone) == 1 && change(Blocks::Stone, Air) == 1 && change(Blocks::Water, Blocks::Stone) == 1);
    assert(change(Air, Blocks::Water) == 0 && change(Blocks::Water, Air) == 0);

    const BlockId closed = Blocks::OakDoor;
    const std::vector<BlockChange> door{ { cell, closed, withState(closed, 8) },
                                         { { cell.x, cell.y + 1, cell.z }, withState(closed, 16), withState(closed, 24) } };
    assert(voicesAfter([&] { scape.blocksChanged(door); }) == 1);
    const std::vector<BlockChange> many(20, BlockChange{ cell, Blocks::Stone, Air });
    assert(voicesAfter([&] { scape.blocksChanged(many); }) == 1);
    assert(voicesAfter([&] { scape.blocksLanded(many); }) == 3);

    const BlockChange distant{ { cell.x + 80, cell.y, cell.z }, Air, Blocks::Sand };
    assert(voicesAfter([&] { scape.blocksLanded({ &distant, 1 }); }) == 0);

    const auto movement = [&](Movement kind, float strength) {
        const MovementEvent event{ kind, strength };
        return voicesAfter([&] { scape.moved({ &event, 1 }, hearing, weather, world); });
    };
    assert(movement(Movement::Step, 1.0f) == 1 && movement(Movement::Land, 1.0f) == 2 && movement(Movement::Climb, 1.0f) == 1);
    assert(movement(Movement::Swim, 1.0f) == 1 && movement(Movement::EnterWater, 1.0f) == 1);

    weather.strikes[0] = { .active = true, .x = 700.0, .z = 0.0, .groundY = 80.0f, .distance = 686.0f, .seed = 77u };
    assert(voicesAfter([] {}) >= 1);
    weather.strikes[0].active = false;
    listen(18.0f);
    assert(mixer->activeVoices() == 0);
    weather.strikes[0] = { .active = true, .x = 700.0, .z = 0.0, .groundY = 80.0f, .distance = 686.0f, .seed = 78u };
    listen(1.8f);
    assert(mixer->activeVoices() == 0);
    listen(3.0f);
    assert(mixer->activeVoices() == 3);
    listen(16.0f);
    weather.strikes[0] = { .active = true, .x = 90.0, .z = 0.0, .groundY = 80.0f, .distance = 90.0f, .seed = 79u };
    listen(0.3f);
    assert(mixer->activeVoices() >= 1);
    listen(3.0f);
    assert(mixer->activeVoices() == 4);

    scape.setMuted(true);
    listen(1.0f);
    assert(listen(0.5f) < 1.0e-4f);
}

void testLandings(ChunkManager& world)
{
    GravityBlocks gravity;
    const Int3 start{ kX - 3, kY + 6, kZ };
    assert(world.setBlock(start.x, start.y - 4, start.z, Blocks::Stone));
    assert(world.setBlock(start.x, start.y, start.z, Blocks::Sand));
    gravity.notify(start);
    int landings = 0;
    for (int step = 0; step < 12; ++step) {
        gravity.step(world);
        for (const BlockChange& landing : gravity.landed()) {
            ++landings;
            assert(landing.after == Blocks::Sand && landing.cell == (Int3{ start.x, start.y - 3, start.z }));
        }
    }
    assert(landings == 1 && gravity.idle());
    gravity.notify({ start.x, start.y - 3, start.z });
    gravity.step(world);
    assert(gravity.landed().empty());
}
}

int main()
{
    ChunkManager world(1);
    world.initializeStarterWorld(kDefaultWorldSeed);
    world.loadAround({ 0, 0, 0 }, 2);
    testMaterials();
    testStride();
    testRooms(world);
    testSoundscape(world);
    testLandings(world);
    std::cout << "Soundscape smoke passed\n";
    return 0;
}
