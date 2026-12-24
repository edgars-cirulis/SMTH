#include "Body.hpp"

#include "engine/voxel/Fluids.hpp"

#include <algorithm>
#include <cmath>

namespace Game {
namespace {
using Engine::Voxel::BlockView;
using Engine::Voxel::Box;
using Engine::Voxel::BoxKind;
constexpr double kSkin = 1.0e-4;
constexpr double kWaterDrag = 3.2;
constexpr double kTerminalSpeed = 60.0;

int cellOf(double value)
{
    return static_cast<int>(std::floor(value));
}

template <class Visit>
void eachBox(const glm::dvec3& low, const glm::dvec3& high, BlockView& blocks, Visit&& visit)
{
    for (int y = cellOf(low.y) - 1; y <= cellOf(high.y); ++y)
        for (int z = cellOf(low.z); z <= cellOf(high.z); ++z)
            for (int x = cellOf(low.x); x <= cellOf(high.x); ++x)
                for (const Box& box : blocks.boxes(x, y, z, BoxKind::Collision))
                    visit(glm::dvec3(x + box.x0 / 16.0, y + box.y0 / 16.0, z + box.z0 / 16.0),
                          glm::dvec3(x + box.x1 / 16.0, y + box.y1 / 16.0, z + box.z1 / 16.0));
}

double clearDistance(const Body& body, int axis, double distance, BlockView& blocks)
{
    if (distance == 0.0)
        return 0.0;
    const glm::dvec3 low = body.low();
    const glm::dvec3 high = body.high();
    glm::dvec3 reachLow = low;
    glm::dvec3 reachHigh = high;
    (distance < 0.0 ? reachLow : reachHigh)[axis] += distance;
    const int first = (axis + 1) % 3;
    const int second = (axis + 2) % 3;
    eachBox(reachLow, reachHigh, blocks, [&](const glm::dvec3& boxLow, const glm::dvec3& boxHigh) {
        if (high[first] <= boxLow[first] + kSkin || low[first] >= boxHigh[first] - kSkin || high[second] <= boxLow[second] + kSkin ||
            low[second] >= boxHigh[second] - kSkin)
            return;
        if (distance > 0.0 && high[axis] <= boxLow[axis] + kSkin)
            distance = std::min(distance, std::max(0.0, boxLow[axis] - high[axis]));
        else if (distance < 0.0 && low[axis] >= boxHigh[axis] - kSkin)
            distance = std::max(distance, std::min(0.0, boxHigh[axis] - low[axis]));
    });
    return distance;
}

bool moveSideways(Body& body, const glm::dvec3& wanted, BlockView& blocks)
{
    bool blocked = false;
    const int first = std::abs(wanted.x) >= std::abs(wanted.z) ? 0 : 2;
    for (const int axis : { first, 2 - first }) {
        const double travelled = clearDistance(body, axis, wanted[axis], blocks);
        body.position[axis] += travelled;
        blocked |= std::abs(travelled - wanted[axis]) > 1.0e-9;
    }
    return blocked;
}
}

bool Body::overlaps(const glm::dvec3& otherLow, const glm::dvec3& otherHigh) const noexcept
{
    const glm::dvec3 a = low();
    const glm::dvec3 b = high();
    return a.x < otherHigh.x && b.x > otherLow.x && a.y < otherHigh.y && b.y > otherLow.y && a.z < otherHigh.z && b.z > otherLow.z;
}

bool bodyFits(const Body& body, const glm::dvec3& position, BlockView& blocks)
{
    Body probe = body;
    probe.position = position;
    bool free = true;
    eachBox(probe.low(), probe.high(), blocks,
            [&](const glm::dvec3& low, const glm::dvec3& high) { free = free && !probe.overlaps(low + kSkin, high - kSkin); });
    return free;
}

void moveBody(Body& body, double seconds, const BodyRules& rules, BlockView& blocks)
{
    const auto blockAt = [&blocks](int x, int y, int z) { return blocks.get(x, y, z); };
    const int x = cellOf(body.position.x);
    const int z = cellOf(body.position.z);
    const int waist = cellOf(body.position.y + 0.4 * body.height);
    const Engine::Voxel::BlockId inside = blocks.get(x, waist, z);
    const double surface = waist + Engine::Voxel::waterHeight(blockAt, x, waist, z);
    body.inWater = surface > body.position.y + 0.4 * body.height;
    body.inLava = inside == Engine::Voxel::Blocks::Lava || blocks.get(x, cellOf(body.position.y + 0.1), z) == Engine::Voxel::Blocks::Lava;

    body.velocity.y -= rules.gravity * seconds;
    if (body.inWater) {
        const double depth = std::min(1.0, (surface - body.position.y) / body.height);
        body.velocity.y += rules.buoyancy * depth * seconds;
        body.velocity *= std::exp(-kWaterDrag * seconds);
        const Engine::Voxel::WaterFlow flow = Engine::Voxel::waterFlow(blockAt, x, waist, z);
        body.velocity += glm::dvec3(flow.x, 0.0, flow.z) * (5.0 * seconds);
    } else {
        const double drag = std::exp(-(body.grounded ? rules.groundDrag : rules.drag) * seconds);
        body.velocity.x *= drag;
        body.velocity.z *= drag;
    }
    body.velocity.y = std::clamp(body.velocity.y, -kTerminalSpeed, kTerminalSpeed);

    const glm::dvec3 wanted = body.velocity * seconds;
    const double falling = clearDistance(body, 1, wanted.y, blocks);
    const bool landed = wanted.y < 0.0 && falling > wanted.y + 1.0e-9;
    body.position.y += falling;
    if (falling < 0.0 && !body.inWater)
        body.fallen -= falling;
    body.landedFrom = 0.0;
    if (landed) {
        body.landedFrom = body.fallen;
        body.fallen = 0.0;
        body.velocity.y = body.velocity.y < -3.0 ? -rules.bounce * body.velocity.y : 0.0;
    } else if (falling != wanted.y) {
        body.velocity.y = 0.0;
    }
    if (body.inWater)
        body.fallen = 0.0;
    const bool stands = landed || (body.grounded && wanted.y <= 0.0 && clearDistance(body, 1, -0.02, blocks) > -0.019);
    body.grounded = stands;

    const Body before = body;
    body.blocked = moveSideways(body, wanted, blocks);
    if (body.blocked && rules.stepUp > 0.0 && body.grounded) {
        Body raised = before;
        raised.position.y += clearDistance(raised, 1, rules.stepUp, blocks);
        const bool stillBlocked = moveSideways(raised, wanted, blocks);
        raised.position.y += clearDistance(raised, 1, -rules.stepUp - 0.01, blocks);
        const auto gained = [&](const Body& moved) {
            return std::hypot(moved.position.x - before.position.x, moved.position.z - before.position.z);
        };
        if (gained(raised) > gained(body) + 1.0e-6) {
            body.position = raised.position;
            body.blocked = stillBlocked;
        }
    }
    if (body.blocked) {
        if (std::abs(body.position.x - before.position.x - wanted.x) > 1.0e-9)
            body.velocity.x = 0.0;
        if (std::abs(body.position.z - before.position.z - wanted.z) > 1.0e-9)
            body.velocity.z = 0.0;
    }
}

bool seesThrough(const glm::dvec3& from, const glm::dvec3& to, BlockView& blocks)
{
    const glm::dvec3 line = to - from;
    const double length = glm::length(line);
    const int steps = static_cast<int>(length / 0.25) + 1;
    for (int i = 1; i < steps; ++i) {
        const glm::dvec3 at = from + line * (static_cast<double>(i) / steps);
        const Engine::Voxel::BlockDefinition& block = Engine::Voxel::blockDefinition(blocks.get(cellOf(at.x), cellOf(at.y), cellOf(at.z)));
        if (block.solid && block.occludesFaces)
            return false;
    }
    return true;
}
}
