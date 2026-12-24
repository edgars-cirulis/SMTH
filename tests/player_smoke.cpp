#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Fluids.hpp"
#include "game/Player.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <functional>
#include <iostream>
#include <numbers>

using namespace Game;

namespace {
void simulate(Player& player, const MoveInput& input, int ticks, const Player::SolidQuery& world, const Player::SolidQuery& water = {})
{
    for (int i = 0; i < ticks; ++i)
        player.tick(input, world, water);
}

bool near(double value, double expected, double tolerance = 0.05)
{
    return std::abs(value - expected) <= tolerance;
}
}

namespace {
Player::BoxQuery boxWorld(std::function<Engine::Voxel::BoxList(int, int, int)> shape)
{
    return [shape](int x, int y, int z) {
        Engine::Voxel::BoxList boxes;
        if (y < 0)
            boxes.add(0, 0, 0, 16, 16, 16);
        else
            boxes = shape(x, y, z);
        return boxes;
    };
}

void simulateBoxes(Player& player,
                   const MoveInput& input,
                   int ticks,
                   const Player::BoxQuery& boxes,
                   const Player::SolidQuery& climbable = {})
{
    Player::Surroundings around;
    around.isSolid = [](int, int y, int) { return y < 0; };
    around.boxes = boxes;
    around.climbable = climbable;
    for (int i = 0; i < ticks; ++i)
        player.tick(input, around);
}

void testShapedCollision()
{
    using Engine::Voxel::BoxList;
    constexpr double kEyes = 1.62;
    MoveInput walk;
    walk.forward = true;

    const auto slabWall = boxWorld([](int x, int y, int) {
        BoxList boxes;
        if (x >= 3 && y == 0)
            boxes.add(0, 0, 0, 16, 8, 16);
        return boxes;
    });
    Player stepper;
    stepper.spawn({ 0.5, kEyes, 0.5 }, 0.0f, 0.0f);
    simulateBoxes(stepper, {}, 5, slabWall);
    simulateBoxes(stepper, walk, 40, slabWall);
    assert(stepper.grounded());
    assert(stepper.pose().position.x > 4.5);
    assert(near(stepper.pose().position.y, kEyes + 0.5, 0.02));

    const auto fullWall = boxWorld([](int x, int y, int) {
        BoxList boxes;
        if (x >= 3 && y == 0)
            boxes.add(0, 0, 0, 16, 16, 16);
        return boxes;
    });
    Player blocked;
    blocked.spawn({ 0.5, kEyes, 0.5 }, 0.0f, 0.0f);
    simulateBoxes(blocked, {}, 5, fullWall);
    simulateBoxes(blocked, walk, 40, fullWall);
    assert(near(blocked.pose().position.x, 3.0 - 0.3, 0.001));
    assert(near(blocked.pose().position.y, kEyes, 0.001));

    const auto stairs = boxWorld([](int x, int y, int) {
        BoxList boxes;
        if (x >= 3 && x <= 5 && y == x - 3) {
            boxes.add(0, 0, 0, 16, 8, 16);
            boxes.add(8, 8, 0, 16, 16, 16);
        } else if (x >= 3 && x <= 5 && y < x - 3) {
            boxes.add(0, 0, 0, 16, 16, 16);
        }
        return boxes;
    });
    Player climber;
    climber.spawn({ 0.5, kEyes, 0.5 }, 0.0f, 0.0f);
    simulateBoxes(climber, {}, 5, stairs);
    simulateBoxes(climber, walk, 24, stairs);
    assert(climber.grounded() && climber.pose().position.y > kEyes + 2.5);

    const auto fence = boxWorld([](int x, int y, int) {
        BoxList boxes;
        if (x == 3 && y == 0)
            boxes.add(6, 0, 6, 10, 24, 10);
        return boxes;
    });
    Player jumper;
    jumper.spawn({ 0.5, kEyes, 0.5 }, 0.0f, 0.0f);
    simulateBoxes(jumper, {}, 5, fence);
    MoveInput hop = walk;
    hop.jump = true;
    simulateBoxes(jumper, hop, 30, fence);
    assert(jumper.pose().position.x < 3.0751 && jumper.pose().position.x > 3.0);
    Player passer;
    passer.spawn({ 0.5, kEyes, 0.0 }, 0.0f, 0.0f);
    simulateBoxes(passer, {}, 5, fence);
    simulateBoxes(passer, walk, 40, fence);
    assert(passer.pose().position.x > 4.0);

    Player overlap;
    overlap.spawn({ 2.5, kEyes, 2.5 }, 0.0f, 0.0f);
    BoxList slab;
    slab.add(0, 0, 0, 16, 8, 16);
    BoxList head;
    head.add(0, 8, 0, 16, 16, 16);
    BoxList torch;
    torch.add(7, 0, 7, 9, 10, 9);
    assert(overlap.intersects({ 2, 0, 2 }, slab) && overlap.intersects({ 2, 1, 2 }, head));
    assert(!overlap.intersects({ 2, 2, 2 }, slab) && !overlap.intersects({ 3, 0, 2 }, slab));
    assert(!overlap.intersects({ 2, 0, 2 }, BoxList{}));
    overlap.spawn({ 2.5, 1.0 + kEyes, 2.5 }, 0.0f, 0.0f);
    assert(!overlap.intersects({ 2, 0, 2 }, slab) && overlap.intersects({ 2, 1, 2 }, slab));

    const Player::SolidQuery ladder = [](int x, int y, int z) { return x == 0 && z == 0 && y >= 0 && y < 6; };
    const auto ladderWall = boxWorld([](int x, int y, int z) {
        BoxList boxes;
        if (x == -1 && z == 0 && y >= 0 && y < 6)
            boxes.add(0, 0, 0, 16, 16, 16);
        if (x == 0 && z == 0 && y >= 0 && y < 6)
            boxes.add(0, 0, 0, 3, 16, 16);
        return boxes;
    });
    Player rider;
    rider.spawn({ 0.5, kEyes, 0.5 }, std::numbers::pi_v<float>, 0.0f);
    simulateBoxes(rider, {}, 5, ladderWall, ladder);
    assert(near(rider.pose().position.y, kEyes, 0.01));
    simulateBoxes(rider, walk, 15, ladderWall, ladder);
    assert(rider.climbing());
    const double climbed = rider.pose().position.y;
    assert(climbed > kEyes + 1.5);
    MoveInput up;
    up.jump = true;
    simulateBoxes(rider, up, 8, ladderWall, ladder);
    assert(rider.pose().position.y > climbed + 1.0);
    MoveInput hold;
    hold.sneak = true;
    simulateBoxes(rider, hold, 10, ladderWall, ladder);
    const double held = rider.pose().position.y;
    simulateBoxes(rider, hold, 20, ladderWall, ladder);
    assert(near(rider.pose().position.y, held, 0.01));
    simulateBoxes(rider, {}, 10, ladderWall, ladder);
    assert(rider.pose().position.y < held - 0.5);
    assert(rider.verticalSpeed() > -3.2f);
    simulateBoxes(rider, {}, 80, ladderWall, ladder);
    assert(near(rider.pose().position.y, kEyes, 0.05));

    Player faller;
    faller.spawn({ 5.5, 10.0, 0.5 }, 0.0f, 0.0f);
    simulateBoxes(faller, {}, 8, ladderWall, ladder);
    assert(!faller.climbing() && faller.verticalSpeed() < -1.0f);
}
}

int main()
{
    constexpr double kEyes = 1.62;
    const Player::SolidQuery world = [](int x, int y, int) { return y < 0 || (x >= 8 && y < 3); };

    Player player;
    player.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
    simulate(player, {}, 40, world);
    assert(player.grounded());
    assert(near(player.pose().position.y, kEyes, 1.0e-6));

    MoveInput walk;
    walk.forward = true;
    simulate(player, walk, 30, world);
    assert(near(player.horizontalSpeed(), 4.317, 0.01));
    assert(player.pose().position.x > 2.0 && near(player.pose().position.z, 0.5, 1.0e-9));
    simulate(player, {}, 12, world);
    assert(player.horizontalSpeed() < 0.01f);

    Player runner;
    runner.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
    MoveInput sprint = walk;
    sprint.sprint = true;
    simulate(runner, sprint, 16, world);
    assert(runner.sprinting());
    assert(near(runner.horizontalSpeed(), 5.612, 0.02));
    simulate(runner, sprint, 60, world);
    assert(near(runner.pose().position.x, 8.0 - 0.3, 1.0e-6));
    assert(!runner.sprinting() || runner.horizontalSpeed() < 0.01f);

    Player sneaker;
    sneaker.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
    MoveInput sneak = walk;
    sneak.sneak = true;
    sneak.sprint = true;
    simulate(sneaker, sneak, 40, world);
    assert(sneaker.sneaking() && !sneaker.sprinting());
    assert(near(sneaker.horizontalSpeed(), 1.295, 0.02));
    assert(near(sneaker.pose().position.y, 1.27, 0.01));

    Player jumper;
    jumper.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
    simulate(jumper, {}, 5, world);
    MoveInput jump;
    jump.jump = true;
    double apex = 0.0;
    int airborne = 0;
    jumper.tick(jump, world);
    assert(!jumper.grounded());
    for (int i = 0; i < 40 && !(jumper.grounded() && i > 0); ++i) {
        apex = std::max(apex, jumper.pose().position.y - kEyes);
        ++airborne;
        jumper.tick({}, world);
    }
    assert(near(apex, 1.2522, 0.003));
    assert(airborne >= 11 && airborne <= 13);
    assert(jumper.grounded() && near(jumper.pose().position.y, kEyes, 1.0e-6));

    Player bunny;
    bunny.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
    int landings = 0;
    bool wasGrounded = true;
    for (int i = 0; i < 100; ++i) {
        bunny.tick(jump, world);
        if (bunny.grounded() && !wasGrounded)
            ++landings;
        wasGrounded = bunny.grounded();
    }
    assert(landings >= 6 && landings <= 9);

    Player faller;
    faller.spawn({ 0.0, 300.0, 0.5 }, 0.0f, 0.0f);
    const Player::SolidQuery nothing = [](int, int y, int) { return y < -64; };
    simulate(faller, {}, 100, nothing);
    assert(!faller.grounded());
    assert(near(faller.verticalSpeed(), -3.92 * (1.0 - std::pow(0.98, 99.0)) * 20.0, 0.6));

    Player looker;
    looker.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
    looker.look(0.0, -100000.0);
    assert(near(looker.pose().pitch, 1.55, 1.0e-4));
    looker.look(100.0, 0.0);
    assert(near(looker.pose().yaw, 0.25, 1.0e-4));

    Player standing;
    standing.spawn({ 2.5, kEyes, 2.5 }, 0.0f, 0.0f);
    assert(standing.occupies({ 2, 0, 2 }) && standing.occupies({ 2, 1, 2 }));
    assert(!standing.occupies({ 2, -1, 2 }) && !standing.occupies({ 2, 2, 2 }) && !standing.occupies({ 3, 0, 2 }));

    standing.spawn({ 9.5, kEyes, 2.5 }, 0.0f, 0.0f);
    standing.unstick(world);
    assert(near(standing.pose().position.y, kEyes + 3.0, 1.0e-6));

    const Player::SolidQuery platform = [](int x, int y, int) { return y < 0 && x < 4; };
    Player edge;
    edge.spawn({ 1.5, kEyes, 0.5 }, 0.0f, 0.0f);
    simulate(edge, {}, 5, platform);
    MoveInput creep = walk;
    creep.sneak = true;
    simulate(edge, creep, 100, platform);
    assert(edge.grounded());
    assert(edge.pose().position.x > 3.5 && edge.pose().position.x <= 4.0 + 0.3 + 1.0e-6);
    Player faller2;
    faller2.spawn({ 1.5, kEyes, 0.5 }, 0.0f, 0.0f);
    simulate(faller2, walk, 40, platform);
    assert(!faller2.grounded() && faller2.pose().position.y < 0.0);

    Player pilot;
    pilot.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
    simulate(pilot, {}, 5, world);
    MoveInput none;
    pilot.tick(jump, world);
    pilot.tick(none, world);
    pilot.tick(jump, world);
    assert(pilot.flying());
    simulate(pilot, jump, 40, world);
    const double flightHeight = pilot.pose().position.y;
    assert(flightHeight > 5.0);
    assert(near(pilot.verticalSpeed(), 7.5, 0.1));
    MoveInput fly = walk;
    fly.jump = false;
    simulate(pilot, fly, 120, world);
    assert(near(pilot.horizontalSpeed(), 10.89, 0.1));
    assert(near(pilot.pose().position.y, flightHeight, 1.0));
    MoveInput descend;
    descend.sneak = true;
    simulate(pilot, descend, 400, world);
    assert(pilot.grounded() && !pilot.flying());

    Player restored;
    restored.spawn({ 4.5, 30.0, 0.5 }, 1.25f, 0.3f, true);
    assert(restored.flying() && !restored.grounded());
    simulate(restored, none, 40, world);
    assert(restored.flying() && near(restored.pose().position.y, 30.0, 0.5));
    assert(near(restored.pose().position.x, 4.5, 0.01) && std::abs(restored.pose().yaw - 1.25f) < 1e-5f);
    Player walker;
    walker.spawn({ 4.5, kEyes, 0.5 }, 1.25f, 0.3f);
    assert(!walker.flying() && walker.grounded());

    const Player::SolidQuery pool = [](int, int y, int) { return y < 0; };
    const Player::SolidQuery water = [](int x, int y, int) { return x >= 20 && y >= 0 && y < 4; };

    Player swimmer;
    swimmer.spawn({ 22.5, 3.9, 0.5 }, 0.0f, 0.0f);
    assert(!swimmer.inWater());
    simulate(swimmer, {}, 2, pool, water);
    assert(swimmer.inWater());
    simulate(swimmer, {}, 40, pool, water);
    assert(swimmer.verticalSpeed() > -1.0f && swimmer.verticalSpeed() < 0.0f);
    MoveInput swim;
    swim.forward = true;
    simulate(swimmer, swim, 40, pool, water);
    assert(swimmer.horizontalSpeed() < 2.5f && swimmer.horizontalSpeed() > 1.5f);
    simulate(swimmer, jump, 80, pool, water);
    assert(swimmer.pose().position.y > 4.0);

    const Player::SolidQuery bankSolid = [](int x, int y, int) { return (x >= 6 && y < 0) || (x < 6 && y < -3); };
    const Player::SolidQuery bankWater = [](int x, int y, int) { return x < 6 && y >= -3 && y < 0; };
    Player climber;
    climber.spawn({ 3.0, -1.0, 0.5 }, 0.0f, 0.0f);
    MoveInput climb = walk;
    climb.jump = true;
    simulate(climber, climb, 45, bankSolid, bankWater);
    simulate(climber, walk, 30, bankSolid, bankWater);
    assert(climber.grounded() && !climber.inWater());
    assert(climber.pose().position.x > 6.3 && near(climber.pose().position.y, kEyes, 0.05));

    Player dry;
    dry.spawn({ 22.5, 3.9, 0.5 }, 0.0f, 0.0f);
    simulate(dry, {}, 40, pool);
    assert(!dry.inWater() && dry.grounded());

    const auto surroundings = [](double surface, Engine::Voxel::WaterFlow flow = {}, float slipperiness = 0.6f) {
        Player::Surroundings around;
        around.isSolid = [](int, int y, int) { return y < 0; };
        around.waterHeight = [surface](int, int y, int) { return std::clamp(surface - static_cast<double>(y), 0.0, 1.0); };
        around.waterFlow = [flow](int, int y, int) { return y >= 0 ? flow : Engine::Voxel::WaterFlow{}; };
        around.friction = [slipperiness](int, int, int) { return slipperiness; };
        return around;
    };
    const auto run = [](Player& body, const MoveInput& input, int ticks, const Player::Surroundings& around) {
        for (int i = 0; i < ticks; ++i)
            body.tick(input, around);
    };

    {
        const Player::Surroundings stone = surroundings(0.0);
        const Player::Surroundings ice = surroundings(0.0, {}, 0.98f);
        Player onStone;
        Player onIce;
        onStone.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
        onIce.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
        run(onStone, {}, 5, stone);
        run(onIce, {}, 5, ice);
        run(onStone, walk, 5, stone);
        run(onIce, walk, 5, ice);
        assert(onIce.horizontalSpeed() < onStone.horizontalSpeed() * 0.5f);
        run(onStone, walk, 60, stone);
        run(onIce, walk, 60, ice);
        assert(onStone.horizontalSpeed() > 4.0f);
        assert(onIce.horizontalSpeed() > 4.0f);
        run(onStone, {}, 12, stone);
        run(onIce, {}, 12, ice);
        assert(onStone.horizontalSpeed() < 0.05f);
        assert(onIce.horizontalSpeed() > 0.8f);
        assert(onIce.grounded());
    }

    {
        const Player::Surroundings still = surroundings(2.0);
        const Player::Surroundings river = surroundings(2.0, { 1.0, 0.0, 0.0 });
        Player drifter;
        Player resting;
        drifter.spawn({ 0.5, kEyes, 0.5 }, 0.0f, 0.0f);
        resting.spawn({ 0.5, kEyes, 0.5 }, 0.0f, 0.0f);
        run(drifter, {}, 40, river);
        run(resting, {}, 40, still);
        assert(drifter.inWater() && resting.inWater());
        assert(drifter.pose().position.x > 2.0);
        assert(std::abs(resting.pose().position.x - 0.5) < 1.0e-6);
        Player with;
        Player against;
        with.spawn({ 0.5, kEyes, 0.5 }, 0.0f, 0.0f);
        against.spawn({ 0.5, kEyes, 0.5 }, static_cast<float>(std::numbers::pi), 0.0f);
        run(with, walk, 30, river);
        run(against, walk, 30, river);
        assert(std::abs(with.pose().position.x - 0.5) > std::abs(against.pose().position.x - 0.5) + 1.0);
    }

    {
        const Player::Surroundings shallow = surroundings(0.3);
        const Player::Surroundings deeper = surroundings(0.6);
        MoveInput hop;
        hop.jump = true;
        Player waded;
        Player swum;
        waded.spawn({ 0.5, kEyes, 0.5 }, 0.0f, 0.0f);
        swum.spawn({ 0.5, kEyes, 0.5 }, 0.0f, 0.0f);
        run(waded, {}, 5, shallow);
        run(swum, {}, 5, deeper);
        assert(waded.inWater() && swum.inWater());
        run(waded, hop, 2, shallow);
        run(swum, hop, 2, deeper);
        assert(waded.verticalSpeed() > 4.0f);
        assert(swum.verticalSpeed() < 4.0f);
    }

    {
        const Player::Surroundings wading = surroundings(0.5);
        const Player::Surroundings deep = surroundings(6.0);
        Player waderAhead;
        waderAhead.spawn({ 0.5, kEyes, 0.5 }, 0.0f, 0.0f);
        run(waderAhead, sprint, 20, wading);
        assert(waderAhead.inWater() && !waderAhead.eyesInWater());
        assert(!waderAhead.sprinting());

        Player diver;
        diver.spawn({ 0.5, kEyes, 0.5 }, 0.0f, 0.7f);
        run(diver, {}, 2, deep);
        assert(diver.inWater() && diver.eyesInWater());
        run(diver, sprint, 30, deep);
        assert(diver.sprinting() && diver.swimSprinting());
        assert(diver.pose().position.y > 3.0);
        Player paddler;
        paddler.spawn({ 0.5, kEyes, 0.5 }, 0.0f, 0.7f);
        run(paddler, walk, 30, deep);
        assert(!paddler.swimSprinting());
        assert(paddler.pose().position.y < diver.pose().position.y - 1.5);
        Player plunger;
        plunger.spawn({ 0.5, 5.0, 0.5 }, 0.0f, -0.7f);
        run(plunger, {}, 2, deep);
        const double topY = plunger.pose().position.y;
        run(plunger, sprint, 30, deep);
        assert(plunger.pose().position.y < topY - 2.0);
    }

    {
        Player floater;
        floater.spawn({ 0.5, kEyes, 0.5 }, 0.0f, 0.0f);
        run(floater, {}, 3, surroundings(1.0));
        assert(floater.inWater() && !floater.eyesInWater());
        run(floater, {}, 3, surroundings(3.0));
        assert(floater.eyesInWater());
    }

    Player glider;
    glider.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
    glider.tick(walk, world);
    const Pose before = glider.poseAt(0.0f);
    const Pose after = glider.poseAt(1.0f);
    assert(before.position.x < after.position.x);
    assert(near(glider.poseAt(0.5f).position.x, 0.5 * (before.position.x + after.position.x), 1.0e-9));
    const Pose halfway = interpolate({ {}, 3.0f, 0.0f }, { {}, -3.0f, 0.0f }, 0.5f);
    assert(near(std::abs(halfway.yaw), std::numbers::pi, 1.0e-3));

    testShapedCollision();
    std::cout << "Player smoke passed\n";
    return 0;
}
