// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "game/Player.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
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

}  // namespace

int main()
{
    constexpr double kEyes = 1.62;
    // A floor at y = 0 and a wall whose near face is x = 8.
    const Player::SolidQuery world = [](int x, int y, int) { return y < 0 || (x >= 8 && y < 3); };

    // Standing still on the floor.
    Player player;
    player.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
    simulate(player, {}, 40, world);
    assert(player.grounded());
    assert(near(player.pose().position.y, kEyes, 1.0e-6));

    // Walking: 4.317 blocks per second.
    MoveInput walk;
    walk.forward = true;
    simulate(player, walk, 30, world);
    assert(near(player.horizontalSpeed(), 4.317, 0.01));
    assert(player.pose().position.x > 2.0 && near(player.pose().position.z, 0.5, 1.0e-9));
    // Stopping: the speed dies away with the friction of the floor.
    simulate(player, {}, 12, world);
    assert(player.horizontalSpeed() < 0.01f);

    // Sprinting: 5.612 blocks per second, and the view widens (done by the app).
    Player runner;
    runner.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
    MoveInput sprint = walk;
    sprint.sprint = true;
    simulate(runner, sprint, 16, world);
    assert(runner.sprinting());
    assert(near(runner.horizontalSpeed(), 5.612, 0.02));
    // Into the wall: stops half a body width short of it, and the sprint ends.
    simulate(runner, sprint, 60, world);
    assert(near(runner.pose().position.x, 8.0 - 0.3, 1.0e-6));
    assert(!runner.sprinting() || runner.horizontalSpeed() < 0.01f);

    // Sneaking: 1.295 blocks per second, lower eyes, and no sprint.
    Player sneaker;
    sneaker.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
    MoveInput sneak = walk;
    sneak.sneak = true;
    sneak.sprint = true;
    simulate(sneaker, sneak, 40, world);
    assert(sneaker.sneaking() && !sneaker.sprinting());
    assert(near(sneaker.horizontalSpeed(), 1.295, 0.02));
    assert(near(sneaker.pose().position.y, 1.27, 0.01));

    // A jump rises 1.2522 blocks and takes 12 ticks.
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

    // Holding jump jumps again as soon as the player lands, every ten ticks at most.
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

    // Free fall approaches the terminal speed of 3.92 blocks per tick: after t ticks
    // it is 3.92 * (1 - 0.98^t), and the body has fallen further than a block per
    // tick on average well before that.
    Player faller;
    faller.spawn({ 0.0, 300.0, 0.5 }, 0.0f, 0.0f);
    const Player::SolidQuery nothing = [](int, int y, int) { return y < -64; };
    simulate(faller, {}, 100, nothing);
    assert(!faller.grounded());
    assert(near(faller.verticalSpeed(), -3.92 * (1.0 - std::pow(0.98, 99.0)) * 20.0, 0.6));

    // Looking is not part of a tick: it moves the view at once.
    Player looker;
    looker.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
    looker.look(0.0, -100000.0);
    assert(near(looker.pose().pitch, 1.55, 1.0e-4));
    looker.look(100.0, 0.0);
    assert(near(looker.pose().yaw, 0.25, 1.0e-4));

    // The body covers two cells from the floor, and nothing beside them.
    Player standing;
    standing.spawn({ 2.5, kEyes, 2.5 }, 0.0f, 0.0f);
    assert(standing.occupies({ 2, 0, 2 }) && standing.occupies({ 2, 1, 2 }));
    assert(!standing.occupies({ 2, -1, 2 }) && !standing.occupies({ 2, 2, 2 }) && !standing.occupies({ 3, 0, 2 }));

    // A spawn point that has been built over moves up to the first free spot.
    standing.spawn({ 9.5, kEyes, 2.5 }, 0.0f, 0.0f);
    standing.unstick(world);
    assert(near(standing.pose().position.y, kEyes + 3.0, 1.0e-6));

    // Sneaking stops at the edge of a platform: x < 4 is floor, beyond it a drop.
    const Player::SolidQuery platform = [](int x, int y, int) { return y < 0 && x < 4; };
    Player edge;
    edge.spawn({ 1.5, kEyes, 0.5 }, 0.0f, 0.0f);
    simulate(edge, {}, 5, platform);
    MoveInput creep = walk;
    creep.sneak = true;
    simulate(edge, creep, 100, platform);
    assert(edge.grounded());
    // The body never leaves the floor: its centre goes no further than 0.3 past the edge.
    assert(edge.pose().position.x > 3.5 && edge.pose().position.x <= 4.0 + 0.3 + 1.0e-6);
    // Without sneaking it walks off.
    Player faller2;
    faller2.spawn({ 1.5, kEyes, 0.5 }, 0.0f, 0.0f);
    simulate(faller2, walk, 40, platform);
    assert(!faller2.grounded() && faller2.pose().position.y < 0.0);

    // Double tap on jump turns flight on; it moves up and down with jump and sneak.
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
    // It landed, and flight ended with that.
    assert(pilot.grounded() && !pilot.flying());

    // A pool: floor at y = 0 below a 4 block deep column of water over x >= 20.
    const Player::SolidQuery pool = [](int, int y, int) { return y < 0; };
    const Player::SolidQuery water = [](int x, int y, int) { return x >= 20 && y >= 0 && y < 4; };

    Player swimmer;
    swimmer.spawn({ 22.5, 3.9, 0.5 }, 0.0f, 0.0f);
    assert(!swimmer.inWater());
    simulate(swimmer, {}, 2, pool, water);
    assert(swimmer.inWater());
    // Without input the player sinks slowly, far slower than free fall.
    simulate(swimmer, {}, 40, pool, water);
    assert(swimmer.verticalSpeed() > -1.0f && swimmer.verticalSpeed() < 0.0f);
    // Swimming ahead: about two blocks per second.
    MoveInput swim;
    swim.forward = true;
    simulate(swimmer, swim, 40, pool, water);
    assert(swimmer.horizontalSpeed() < 2.5f && swimmer.horizontalSpeed() > 1.5f);
    // Jump swims up, about 3.2 blocks per second, and out over the surface.
    simulate(swimmer, jump, 80, pool, water);
    assert(swimmer.pose().position.y > 4.0);

    // Pushing against a bank lifts the player out of the water: a pool, three deep, with a bank level with the water.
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

    // Without a water query the same column is empty air.
    Player dry;
    dry.spawn({ 22.5, 3.9, 0.5 }, 0.0f, 0.0f);
    simulate(dry, {}, 40, pool);
    assert(!dry.inWater() && dry.grounded());

    // The pose between two ticks is a blend; angles interpolate the short way around.
    Player glider;
    glider.spawn({ 0.0, kEyes, 0.5 }, 0.0f, 0.0f);
    glider.tick(walk, world);
    const Pose before = glider.poseAt(0.0f);
    const Pose after = glider.poseAt(1.0f);
    assert(before.position.x < after.position.x);
    assert(near(glider.poseAt(0.5f).position.x, 0.5 * (before.position.x + after.position.x), 1.0e-9));
    const Pose halfway = interpolate({ {}, 3.0f, 0.0f }, { {}, -3.0f, 0.0f }, 0.5f);
    assert(near(std::abs(halfway.yaw), std::numbers::pi, 1.0e-3));

    std::cout << "Player smoke passed\n";
    return 0;
}
