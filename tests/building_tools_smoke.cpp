#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/BlockShapes.hpp"
#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "game/Debris.hpp"
#include "game/EditHistory.hpp"
#include "game/HeldItem.hpp"
#include "game/Player.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace Engine::Voxel;
using namespace Game;

namespace {
constexpr int kX = 5;
constexpr int kY = 170;
constexpr int kZ = 6;
const EditHistory::CellCheck kAnywhere = [](const PlacedBlock&) { return true; };

EditHistory::Changes edit(ChunkManager& world, const std::vector<PlacedBlock>& blocks)
{
    EditHistory::Changes changes;
    world.setBlocks(blocks, ChunkManager::LightUpdate::Now, &changes);
    return changes;
}

void testChangesAreReported(ChunkManager& world)
{
    assert(edit(world, { { { kX, kY, kZ }, Blocks::Stone } }).size() == 1);
    assert(edit(world, { { { kX, kY, kZ }, Blocks::Stone } }).empty());
    assert(edit(world, { { { kX, kY + 1, kZ }, Blocks::Torch } }).size() == 1);

    const EditHistory::Changes broken = edit(world, { { { kX, kY, kZ }, Air } });
    assert(broken.size() == 2);
    assert(broken[0].cell == (Int3{ kX, kY, kZ }) && broken[0].before == Blocks::Stone && broken[0].after == Air);
    assert(broken[1].cell == (Int3{ kX, kY + 1, kZ }) && broken[1].before == Blocks::Torch && broken[1].after == Air);
}

void testUndoAndRedo(ChunkManager& world)
{
    EditHistory history;
    assert(history.undo(world, kAnywhere).empty() && history.redo(world, kAnywhere).empty());

    history.record(edit(world, { { { kX, kY, kZ }, Blocks::Stone } }));
    history.record(edit(world, { { { kX, kY + 1, kZ }, Blocks::Torch } }));
    history.record(edit(world, { { { kX, kY, kZ }, Air } }));
    history.record({});
    assert(history.undoSteps() == 3 && history.redoSteps() == 0);
    assert(world.getBlock(kX, kY + 1, kZ) == Air);

    assert(!history.undo(world, kAnywhere).empty());
    assert(world.getBlock(kX, kY, kZ) == Blocks::Stone && world.getBlock(kX, kY + 1, kZ) == Blocks::Torch);
    assert(!history.undo(world, kAnywhere).empty());
    assert(world.getBlock(kX, kY, kZ) == Blocks::Stone && world.getBlock(kX, kY + 1, kZ) == Air);
    assert(!history.redo(world, kAnywhere).empty());
    assert(world.getBlock(kX, kY + 1, kZ) == Blocks::Torch);
    assert(!history.redo(world, kAnywhere).empty());
    assert(world.getBlock(kX, kY, kZ) == Air && world.getBlock(kX, kY + 1, kZ) == Air);
    assert(history.redo(world, kAnywhere).empty());

    assert(history.undo(world, [](const PlacedBlock& block) { return block.id == Air; }).empty());
    assert(history.undoSteps() == 3 && world.getBlock(kX, kY, kZ) == Air);

    assert(!history.undo(world, kAnywhere).empty());
    history.record(edit(world, { { { kX + 1, kY, kZ }, Blocks::Glass } }));
    assert(history.redoSteps() == 0 && history.undoSteps() == 3);

    world.setBlock(kX + 1, kY, kZ, Blocks::Cobblestone);
    assert(!history.undo(world, kAnywhere).empty());
    assert(world.getBlock(kX + 1, kY, kZ) == Blocks::Cobblestone && world.getBlock(kX, kY + 1, kZ) == Air);
    assert(history.undoSteps() == 1 && history.redoSteps() == 1);

    EditHistory far;
    far.record({ { { 100000, kY, 0 }, Air, Blocks::Stone } });
    assert(far.undo(world, kAnywhere).empty() && far.undoSteps() == 1);

    EditHistory full;
    for (std::size_t i = 0; i < EditHistory::kMaxSteps + 20; ++i)
        full.record({ { { 0, kY, 0 }, Air, Blocks::Stone } });
    assert(full.undoSteps() == EditHistory::kMaxSteps);
}

void testDebris()
{
    const auto ground = [](int, int y, int) { return y < 0; };
    Debris debris;
    debris.burst({ 0, 0, 0 }, Air, shapeBoxes(Air, BoxKind::Visual), {});
    debris.burst({ 0, 0, 0 }, Blocks::ShortGrass, shapeBoxes(Blocks::ShortGrass, BoxKind::Visual), {});
    debris.burst({ 0, 0, 0 }, Blocks::Water, shapeBoxes(Blocks::Water, BoxKind::Visual), {});
    assert(debris.count() == 0);

    debris.burst({ 0, 0, 0 }, Blocks::Stone, shapeBoxes(Blocks::Stone, BoxKind::Visual), { 0.5f, 0.25f });
    assert(debris.count() == Debris::kPiecesPerBlock);
    std::vector<Engine::Render::AvatarInstance> parts;
    debris.append(parts, glm::dvec3(0.0));
    assert(parts.size() == Debris::kPiecesPerBlock);
    for (const Engine::Render::AvatarInstance& part : parts) {
        assert(part.skyLight == 0.5f && part.blockLight == 0.25f);
        assert(glm::all(glm::greaterThan(part.position, glm::vec3(-0.3f))) && glm::all(glm::lessThan(part.position, glm::vec3(1.3f))));
    }

    for (int frame = 0; frame < 30; ++frame) {
        debris.update(1.0f / 60.0f, ground);
        parts.clear();
        debris.append(parts, glm::dvec3(0.0));
        for (const Engine::Render::AvatarInstance& part : parts)
            assert(std::isfinite(part.position.x) && part.position.y > -0.3f);
    }
    for (int frame = 0; frame < 60; ++frame)
        debris.update(1.0f / 30.0f, ground);
    assert(debris.count() == 0);

    for (int i = 0; i < 40; ++i)
        debris.burst({ i, 0, 0 }, Blocks::Stone, shapeBoxes(Blocks::Stone, BoxKind::Visual), {});
    assert(debris.count() <= Debris::kMaxPieces && debris.count() > Debris::kMaxPieces - Debris::kPiecesPerBlock);
}

void testHeldItem()
{
    Pose eye;
    eye.position = { 3.0, 70.0, -2.0 };
    eye.yaw = 0.7f;
    eye.pitch = -0.4f;
    const auto partsOf = [&](HeldItem& item, ItemId id) {
        for (int i = 0; i < 20; ++i)
            item.update(0.05f, id);
        std::vector<Engine::Render::AvatarInstance> parts;
        item.append(parts, eye, glm::dvec3(0.0), {}, {});
        return parts;
    };
    HeldItem item;
    const std::size_t arm = partsOf(item, kNoItem).size();
    assert(arm > 30 && arm < 60);
    assert(partsOf(item, Blocks::Stone).size() == arm + 1);
    assert(partsOf(item, Blocks::FirstStairs).size() >= arm + 2);
    assert(partsOf(item, Items::Bow).size() > 2 * arm);

    const auto cutOpen = [&](const std::vector<Engine::Render::AvatarInstance>& parts, float edge) {
        for (const Engine::Render::AvatarInstance& part : parts) {
            const glm::quat turn(part.rotation.w, part.rotation.x, part.rotation.y, part.rotation.z);
            for (int step = 0; step < 21 * 5 * 5; ++step) {
                const glm::vec3 share{ float(step % 5) / 4.0f, float(step / 5 % 5) / 4.0f, float(step / 25) / 20.0f };
                const glm::vec3 offset = part.position + turn * (share * part.size * part.scale) - glm::vec3(eye.position);
                const float depth = glm::dot(offset, eye.forward());
                if (depth < kNearPlane || depth > 1.08f * kNearPlane)
                    continue;
                const float side = std::abs(glm::dot(offset, eye.right())) / (edge * 16.0f / 9.0f);
                const float height = std::abs(glm::dot(offset, eye.up())) / edge;
                if (std::max(side, height) < 0.98f * depth)
                    return true;
            }
        }
        return false;
    };
    const auto farthest = [&](const std::vector<Engine::Render::AvatarInstance>& parts) {
        float longest = 0.0f;
        for (const Engine::Render::AvatarInstance& part : parts) {
            const glm::quat turn(part.rotation.w, part.rotation.x, part.rotation.y, part.rotation.z);
            longest = std::max(longest, glm::length(part.position + turn * (0.5f * part.size * part.scale) - glm::vec3(eye.position)));
        }
        return longest;
    };
    bool whole = true;
    for (const ItemId id :
         { kNoItem, ItemId{ Items::IronSword }, ItemId{ Items::IronPickaxe }, ItemId{ Blocks::Stone }, ItemId{ Items::Bow } }) {
        partsOf(item, id);
        for (const float view : { 50.0f, 70.0f, 90.0f, 110.0f }) {
            const float edge = std::tan(0.5f * glm::radians(view));
            for (int style = 0; style <= static_cast<int>(SwingStyle::Smash); ++style) {
                for (float swing = 0.0f; swing < 1.0f; swing += 0.1f) {
                    std::vector<Engine::Render::AvatarInstance> parts;
                    item.append(parts, eye, glm::dvec3(0.0),
                                { .style = static_cast<SwingStyle>(style), .swing = swing, .spread = edge / std::tan(glm::radians(35.0f)) },
                                {});
                    if (cutOpen(parts, edge)) {
                        std::cerr << itemKey(id) << " is cut open at view " << view << " style " << style << " swing " << swing << "\n";
                        whole = false;
                    }
                }
            }
        }
    }
    assert(whole);
    const auto stays = [&](ItemId id) {
        const std::vector<Engine::Render::AvatarInstance> parts = partsOf(item, id);
        const bool fine = !cutOpen(parts, std::tan(glm::radians(35.0f))) && farthest(parts) < 0.60f;
        if (!fine)
            std::cerr << itemKey(id) << " reaches " << farthest(parts) << "\n";
        return fine;
    };
    bool all = true;
    for (ItemId id = kFirstItem; id <= Items::LastItem; ++id)
        all = stays(id) && all;
    for (const BlockId id : kCreativeBlocks)
        all = stays(id) && all;
    assert(all);
}

Player::BoxQuery stairsAhead()
{
    return [](int x, int y, int) {
        BoxList boxes;
        if (y < 0)
            boxes.add(0, 0, 0, 16, 16, 16);
        else if (y == 0 && x >= 3)
            boxes.add(0, 0, 0, 16, 8, 16);
        return boxes;
    };
}

void testSteppingUpIsSmooth()
{
    Player::Surroundings around;
    around.boxes = stairsAhead();
    Player player;
    player.spawn({ 0.5, 1.62, 0.5 }, 0.0f, 0.0f);
    MoveInput walk;
    walk.forward = true;
    double largestEyeRise = 0.0;
    double largestFeetRise = 0.0;
    for (int tick = 0; tick < 60; ++tick) {
        const double eyes = player.pose().position.y;
        const double feet = player.feetAt(1.0f).y;
        player.tick(walk, around);
        largestEyeRise = std::max(largestEyeRise, player.pose().position.y - eyes);
        largestFeetRise = std::max(largestFeetRise, player.feetAt(1.0f).y - feet);
    }
    assert(std::abs(largestFeetRise - 0.5) < 0.01);
    assert(largestEyeRise > 0.05 && largestEyeRise < 0.30);
    assert(std::abs(player.pose().position.y - 2.12) < 0.01);
    assert(std::abs(player.standingEyes().y - 2.12) < 0.01);
}

void testDoubleTapSprints()
{
    const Player::SolidQuery ground = [](int, int y, int) { return y < 0; };
    MoveInput walk;
    walk.forward = true;
    const auto run = [&](int pause) {
        Player player;
        player.spawn({ 0.5, 1.62, 0.5 }, 0.0f, 0.0f);
        player.tick(walk, ground);
        for (int i = 0; i < pause; ++i)
            player.tick({}, ground);
        player.tick(walk, ground);
        player.tick(walk, ground);
        return player.sprinting();
    };
    assert(run(2));
    assert(!run(12));

    Player walker;
    walker.spawn({ 0.5, 1.62, 0.5 }, 0.0f, 0.0f);
    for (int i = 0; i < 40; ++i)
        walker.tick(walk, ground);
    assert(!walker.sprinting());
}
}

int main()
{
    ChunkManager world(1);
    world.initializeStarterWorld(kDefaultWorldSeed);
    world.loadAround({ 0, 0, 0 }, 1);
    testChangesAreReported(world);
    testUndoAndRedo(world);
    testDebris();
    testHeldItem();
    testSteppingUpIsSmooth();
    testDoubleTapSprints();
    std::cout << "Building tools smoke passed\n";
    return 0;
}
