// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "game/Player.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <numbers>

using namespace Game;

namespace {

constexpr float kStep = 1.0f / 128.0f;
constexpr double kEyesOnFloor = 1.62;

void simulate(Player& player, const MoveInput& input, int steps, const Player::SolidQuery& world)
{
    for (int i = 0; i < steps; ++i)
        player.update(input, kStep, world);
}

bool near(double value, double expected, double tolerance = 0.05)
{
    return std::abs(value - expected) <= tolerance;
}

}  // namespace

int main()
{
    // A floor at y = 0 and a wall whose near face is x = 8.
    const Player::SolidQuery world = [](int x, int y, int) { return y < 0 || (x >= 8 && y < 3); };

    Player player;
    player.spawn({ 0.0, kEyesOnFloor, 0.5 }, 0.0f, 0.0f);
    simulate(player, {}, 128, world);
    assert(player.grounded());
    assert(near(player.pose().position.y, kEyesOnFloor));

    MoveInput walk;
    walk.forward = true;
    simulate(player, walk, 64, world);
    assert(near(player.horizontalSpeed(), 4.3));
    assert(player.pose().position.x > 1.5 && near(player.pose().position.z, 0.5));

    // Sprinting into the wall stops half a body width short of it.
    MoveInput sprint = walk;
    sprint.sprint = true;
    simulate(player, sprint, 512, world);
    assert(player.pose().position.x <= 8.0 - 0.3 + 1.0e-3 && near(player.pose().position.x, 7.7, 0.1));
    assert(player.horizontalSpeed() < 0.01f);

    // Holding jump jumps once, not again on landing.
    MoveInput jump;
    jump.jump = true;
    simulate(player, jump, 4, world);
    assert(!player.grounded() && player.verticalSpeed() > 0.0f);
    simulate(player, jump, 252, world);
    assert(player.grounded() && near(player.pose().position.y, kEyesOnFloor));

    MoveInput look;
    look.lookY = -100000.0;
    player.update(look, kStep, world);
    assert(near(player.pose().pitch, 1.55, 1.0e-4));

    // Angles interpolate the short way around.
    const Pose halfway = interpolate({ {}, 3.0f, 0.0f }, { {}, -3.0f, 0.0f }, 0.5f);
    assert(near(std::abs(halfway.yaw), std::numbers::pi, 1.0e-3));

    std::cout << "Player smoke passed\n";
    return 0;
}
