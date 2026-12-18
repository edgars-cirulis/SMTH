#include "Player.hpp"

#include "engine/voxel/VoxelTypes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace Game {

namespace {

// The body.
constexpr double kHalfWidth = 0.30;
constexpr double kStandingHeight = 1.8;
constexpr double kSneakingHeight = 1.5;
constexpr double kStandingEyes = 1.62;
constexpr double kSneakingEyes = 1.27;
// Boxes that only touch do not collide.
constexpr double kEpsilon = 1.0e-7;
constexpr double kStepHeight = 0.6;  // How far down a sneaking player looks for ground.

// Minecraft's numbers, in blocks per tick.
constexpr double kGravity = 0.08;
constexpr double kVerticalDrag = 0.98;
constexpr double kJumpPower = 0.42;
constexpr double kSprintJumpBoost = 0.2;
constexpr int kJumpDelayTicks = 10;
constexpr double kBlockFriction = 0.6;  // Of every block the player can stand on.
constexpr double kAirFriction = 0.91;
constexpr double kWalkSpeed = 0.1;
constexpr double kSprintFactor = 1.3;
constexpr double kAirAcceleration = 0.02;
constexpr double kSprintAirAcceleration = 0.026;
constexpr double kInputScale = 0.98;
constexpr double kSneakInputScale = 0.3;
constexpr double kStopBelow = 0.003;  // Slower than this is standing still.
// Water.
constexpr double kWaterAcceleration = 0.02;
constexpr double kWaterDrag = 0.8;
constexpr double kWaterSprintDrag = 0.9;
constexpr double kWaterVerticalDrag = 0.8;
constexpr double kWaterGravity = kGravity / 16.0;
constexpr double kSwimUp = 0.04;
constexpr double kClimbOutSpeed = 0.3;
constexpr double kClimbOutHeight = 0.6;
// The current pushes by this much per tick at most, and by at least a little when the body is nearly still.
constexpr double kCurrentPush = 0.014;
constexpr double kCurrentMinimumPush = 0.0045;
// In water up to this deep (above the feet) a player on the ground still jumps instead of swimming up.
constexpr double kJumpOutOfWaterDepth = 0.4;
// Sprint-swimming turns the body towards the view: this much of the difference each tick.
constexpr double kSwimSteerLevel = 0.06;
constexpr double kSwimSteerDown = 0.085;
// How far under the surface the eyes can be before they count as in the water, in blocks.
constexpr double kEyeSurfaceMargin = 1.0 / 9.0;
// Flying.
constexpr double kFlySpeed = 0.05;
constexpr double kFlyVerticalPush = 3.0 * kFlySpeed;
constexpr double kFlyVerticalDrag = 0.6;
constexpr int kFlyDoubleTapTicks = 7;

constexpr float kMouseSensitivity = 0.0025f;
constexpr float kMaxPitch = 1.55f;
constexpr glm::vec3 kUp{ 0.0f, 1.0f, 0.0f };

int blockAt(double coordinate)
{
    return static_cast<int>(std::floor(coordinate));
}

// One step of the shortening a sneaking player's move goes through at an edge.
double shorten(double distance)
{
    constexpr double step = 0.05;
    if (distance < step && distance >= -step)
        return 0.0;
    return distance > 0.0 ? distance - step : distance + step;
}

}  // namespace

glm::vec3 Pose::forward() const
{
    return glm::normalize(glm::vec3{ std::cos(pitch) * std::cos(yaw), std::sin(pitch), std::cos(pitch) * std::sin(yaw) });
}

glm::vec3 Pose::right() const
{
    return glm::normalize(glm::cross(forward(), kUp));
}

glm::vec3 Pose::up() const
{
    return glm::normalize(glm::cross(right(), forward()));
}

glm::mat4 Pose::viewMatrix(const glm::dvec3& renderOrigin) const
{
    const glm::vec3 local{ position - renderOrigin };
    return glm::lookAt(local, local + forward(), kUp);
}

Pose interpolate(const Pose& from, const Pose& to, float t)
{
    // Takes the short way around the circle.
    const auto angle = [t](float a, float b) { return a + std::remainder(b - a, 2.0f * std::numbers::pi_v<float>) * t; };
    return { glm::mix(from.position, to.position, static_cast<double>(t)), angle(from.yaw, to.yaw), angle(from.pitch, to.pitch) };
}

glm::mat4 projectionMatrix(float aspect, float verticalFovDegrees)
{
    glm::mat4 projection = glm::perspectiveRH_ZO(glm::radians(verticalFovDegrees), aspect, kNearPlane, kFarPlane);
    projection[1][1] *= -1.0f;
    return projection;
}

void Player::spawn(const glm::dvec3& eyePosition, float yaw, float pitch)
{
    eyeHeight = kStandingEyes;
    feet = eyePosition - glm::dvec3(0.0, eyeHeight, 0.0);
    previousEye = eyePosition;
    current = { eyePosition, yaw, std::clamp(pitch, -kMaxPitch, kMaxPitch) };
    velocity = moved = glm::dvec3(0.0);
    onGround = true;
    swimming = isFlying = isSneaking = isSprinting = horizontalCollision = false;
    jumpDelay = flyTapTimer = 0;
    jumpPress = {};
}

double Player::bodyHeight() const noexcept
{
    return isSneaking ? kSneakingHeight : kStandingHeight;
}

void Player::unstick(const SolidQuery& isSolid)
{
    while (collides(feet, bodyHeight(), isSolid) && feet.y + 1.0 <= static_cast<double>(Engine::Voxel::WorldMaxY))
        feet.y += 1.0;
    current.position = previousEye = feet + glm::dvec3(0.0, eyeHeight, 0.0);
}

void Player::look(double dx, double dy)
{
    current.yaw += static_cast<float>(dx) * kMouseSensitivity;
    current.pitch = std::clamp(current.pitch - static_cast<float>(dy) * kMouseSensitivity, -kMaxPitch, kMaxPitch);
}

Pose Player::poseAt(float t) const
{
    Pose pose = current;
    pose.position = glm::mix(previousEye, current.position, static_cast<double>(std::clamp(t, 0.0f, 1.0f)));
    return pose;
}

bool Player::occupies(Engine::Voxel::Int3 cell) const
{
    const auto overlaps = [](double low, double high, int block) { return low + kEpsilon < block + 1 && high - kEpsilon > block; };
    return overlaps(feet.x - kHalfWidth, feet.x + kHalfWidth, cell.x) && overlaps(feet.y, feet.y + bodyHeight(), cell.y) &&
           overlaps(feet.z - kHalfWidth, feet.z + kHalfWidth, cell.z);
}

bool Player::collides(const glm::dvec3& at, double height, const SolidQuery& isSolid) const
{
    const int minX = blockAt(at.x - kHalfWidth + kEpsilon);
    const int maxX = blockAt(at.x + kHalfWidth - kEpsilon);
    const int minY = blockAt(at.y + kEpsilon);
    const int maxY = blockAt(at.y + height - kEpsilon);
    const int minZ = blockAt(at.z - kHalfWidth + kEpsilon);
    const int maxZ = blockAt(at.z + kHalfWidth - kEpsilon);
    for (int y = minY; y <= maxY; ++y)
        for (int z = minZ; z <= maxZ; ++z)
            for (int x = minX; x <= maxX; ++x)
                if (isSolid(x, y, z))
                    return true;
    return false;
}

bool Player::collidesAt(const glm::dvec3& offset, const SolidQuery& isSolid) const
{
    return collides(feet + offset, bodyHeight(), isSolid);
}

double Player::clearDistance(int axis, double distance, const SolidQuery& isSolid) const
{
    if (distance == 0.0)
        return 0.0;
    const glm::dvec3 low = feet - glm::dvec3(kHalfWidth, 0.0, kHalfWidth);
    const glm::dvec3 high = feet + glm::dvec3(kHalfWidth, bodyHeight(), kHalfWidth);
    const int a = axis;
    const int b = (axis + 1) % 3;
    const int c = (axis + 2) % 3;
    const int b0 = blockAt(low[b] + kEpsilon);
    const int b1 = blockAt(high[b] - kEpsilon);
    const int c0 = blockAt(low[c] + kEpsilon);
    const int c1 = blockAt(high[c] - kEpsilon);

    // Is any block of the layer `layer` along the axis solid across the body?
    const auto layerSolid = [&](int layer) {
        for (int j = b0; j <= b1; ++j) {
            for (int k = c0; k <= c1; ++k) {
                std::array<int, 3> cell{};
                cell[a] = layer;
                cell[b] = j;
                cell[c] = k;
                if (isSolid(cell[0], cell[1], cell[2]))
                    return true;
            }
        }
        return false;
    };

    double result = distance;
    if (distance > 0.0) {
        // Layers from the front face of the body to where the move would end.
        const int first = static_cast<int>(std::ceil(high[a] - kEpsilon));
        const int last = blockAt(high[a] + distance - kEpsilon);
        for (int layer = first; layer <= last; ++layer) {
            if (layerSolid(layer)) {
                result = std::max(0.0, std::min(result, static_cast<double>(layer) - high[a]));
                break;
            }
        }
    } else {
        const int first = blockAt(low[a] + kEpsilon) - 1;
        const int last = blockAt(low[a] + distance - kEpsilon);
        for (int layer = first; layer >= last; --layer) {
            if (layerSolid(layer)) {
                result = std::min(0.0, std::max(result, static_cast<double>(layer + 1) - low[a]));
                break;
            }
        }
    }
    return result;
}

glm::dvec3 Player::keepOnEdge(glm::dvec3 wanted, const SolidQuery& isSolid) const
{
    // The body stays where there is ground within a step below it.
    const auto falls = [&](double dx, double dz) { return !collidesAt({ dx, -kStepHeight, dz }, isSolid); };
    while (wanted.x != 0.0 && falls(wanted.x, 0.0))
        wanted.x = shorten(wanted.x);
    while (wanted.z != 0.0 && falls(0.0, wanted.z))
        wanted.z = shorten(wanted.z);
    while (wanted.x != 0.0 && wanted.z != 0.0 && falls(wanted.x, wanted.z)) {
        wanted.x = shorten(wanted.x);
        wanted.z = shorten(wanted.z);
    }
    return wanted;
}

void Player::moveBody(glm::dvec3 wanted, const SolidQuery& isSolid, bool& blockedHorizontally, bool& blockedBelow)
{
    // Like the game: up and down first, then the longer horizontal move.
    const glm::dvec3 asked = wanted;
    const glm::dvec3 startedAt = feet;
    const double dy = clearDistance(1, wanted.y, isSolid);
    feet.y += dy;
    blockedBelow = asked.y < 0.0 && dy != asked.y;
    if (dy != asked.y)
        velocity.y = 0.0;

    blockedHorizontally = false;
    const std::array<int, 2> order = std::abs(asked.x) >= std::abs(asked.z) ? std::array<int, 2>{ 0, 2 } : std::array<int, 2>{ 2, 0 };
    for (const int axis : order) {
        const double travelled = clearDistance(axis, asked[axis], isSolid);
        feet[axis] += travelled;
        if (travelled != asked[axis]) {
            blockedHorizontally = true;
            velocity[axis] = 0.0;
        }
    }
    moved = feet - startedAt;
}

// Adds speed in the direction the player looks, from the sideways and forward input.
void Player::accelerate(float speed, float strafe, float ahead)
{
    const double lengthSquared = static_cast<double>(strafe) * strafe + static_cast<double>(ahead) * ahead;
    if (lengthSquared < 1.0e-7)
        return;
    // Diagonals are as fast as straight ahead, not faster.
    const double scale = static_cast<double>(speed) * (lengthSquared > 1.0 ? 1.0 / std::sqrt(lengthSquared) : 1.0);
    const double sine = std::sin(static_cast<double>(current.yaw));
    const double cosine = std::cos(static_cast<double>(current.yaw));
    velocity.x += (ahead * cosine - strafe * sine) * scale;
    velocity.z += (ahead * sine + strafe * cosine) * scale;
}

void Player::tick(const MoveInput& input, const SolidQuery& isSolid, const SolidQuery& isWater)
{
    Surroundings around;
    around.isSolid = isSolid;
    if (isWater)
        around.waterHeight = [&isWater](int x, int y, int z) { return isWater(x, y, z) ? 1.0 : 0.0; };
    tick(input, around);
}

Player::WaterContact Player::touchWater(const Surroundings& around) const
{
    WaterContact contact;
    if (!around.waterHeight)
        return contact;
    // The body, a little smaller, so that water that only touches it does not count.
    constexpr double shrink = 0.001;
    const int minX = blockAt(feet.x - kHalfWidth + shrink);
    const int maxX = blockAt(feet.x + kHalfWidth - shrink);
    const int minY = blockAt(feet.y + shrink);
    const int maxY = blockAt(feet.y + bodyHeight() - shrink);
    const int minZ = blockAt(feet.z - kHalfWidth + shrink);
    const int maxZ = blockAt(feet.z + kHalfWidth - shrink);

    glm::dvec3 push{ 0.0 };
    int pushes = 0;
    for (int y = minY; y <= maxY; ++y) {
        for (int z = minZ; z <= maxZ; ++z) {
            for (int x = minX; x <= maxX; ++x) {
                const double height = around.waterHeight(x, y, z);
                if (height <= 0.0)
                    continue;
                const double surface = static_cast<double>(y) + height;
                if (surface < feet.y + shrink)
                    continue;
                contact.height = std::max(contact.height, surface - feet.y);
                if (around.waterFlow) {
                    const Engine::Voxel::WaterFlow flow = around.waterFlow(x, y, z);
                    glm::dvec3 vector{ flow.x, flow.y, flow.z };
                    // Shallow water pushes less.
                    if (contact.height < kJumpOutOfWaterDepth)
                        vector *= contact.height;
                    push += vector;
                    ++pushes;
                }
            }
        }
    }
    if (pushes > 0 && glm::length(push) > 0.0) {
        glm::dvec3 drift = push / static_cast<double>(pushes) * kCurrentPush;
        // A body that is nearly still is moved at least a little, so that it does not stay on a slope of water.
        if (std::abs(velocity.x) < kStopBelow && std::abs(velocity.z) < kStopBelow && glm::length(drift) < kCurrentMinimumPush)
            drift = glm::normalize(drift) * kCurrentMinimumPush;
        contact.push = drift;
    }
    return contact;
}

void Player::tick(const MoveInput& input, const Surroundings& around)
{
    const SolidQuery& isSolid = around.isSolid;
    previousEye = current.position;

    // Creative flight ends on the ground.
    if (onGround && isFlying)
        isFlying = false;
    if (flyTapTimer > 0)
        --flyTapTimer;
    if (jumpPress(input.jump)) {
        if (flyTapTimer > 0) {
            isFlying = !isFlying;
            flyTapTimer = 0;
        } else {
            flyTapTimer = kFlyDoubleTapTicks;
        }
    }

    // Slow speeds are zero.
    for (int axis = 0; axis < 3; ++axis)
        if (std::abs(velocity[axis]) < kStopBelow)
            velocity[axis] = 0.0;

    // The body is in water when any of it is below the surface, and the current carries it.
    const WaterContact contact = touchWater(around);
    swimming = !isFlying && contact.height > 0.0;
    waterDepth = swimming ? contact.height : 0.0;
    if (swimming)
        velocity += contact.push;
    // The eyes are under the surface of the water, or just below it.
    eyesUnderwater = false;
    if (swimming && around.waterHeight) {
        const double eyeLevel = feet.y + eyeHeight - kEyeSurfaceMargin;
        const int eyeBlock = blockAt(eyeLevel);
        eyesUnderwater = static_cast<double>(eyeBlock) + around.waterHeight(blockAt(feet.x), eyeBlock, blockAt(feet.z)) > eyeLevel;
    }

    // Sneaking shrinks the body; standing up needs room.
    const bool wantsSneak = input.sneak && !isFlying;
    if (wantsSneak && !isSneaking) {
        isSneaking = true;
    } else if (!wantsSneak && isSneaking && !collides(feet, kStandingHeight, isSolid)) {
        isSneaking = false;
    }

    // Wading is too slow to run in: sprinting needs dry land or the eyes under water.
    const bool wading = swimming && !eyesUnderwater;
    const bool movingForward = input.forward && !input.back;
    if (!isSprinting && input.sprint && movingForward && !isSneaking && !wading)
        isSprinting = true;
    if (isSprinting && (!movingForward || isSneaking || horizontalCollision || wading))
        isSprinting = false;
    // Sprinting under water is swimming, which goes where the view points; it needs the eyes under to
    // start, and goes on while the body is in water.
    swimSprint = swimming && isSprinting && (swimSprint || eyesUnderwater);

    double strafe = (input.right ? 1.0 : 0.0) - (input.left ? 1.0 : 0.0);
    double ahead = (input.forward ? 1.0 : 0.0) - (input.back ? 1.0 : 0.0);
    if (isSneaking) {
        strafe *= kSneakInputScale;
        ahead *= kSneakInputScale;
    }
    strafe *= kInputScale;
    ahead *= kInputScale;

    // Jumping, swimming up and flying up or down.
    if (jumpDelay > 0)
        --jumpDelay;
    if (isFlying) {
        if (input.sneak)
            velocity.y -= kFlyVerticalPush;
        if (input.jump)
            velocity.y += kFlyVerticalPush;
    } else if (input.jump) {
        // In water deeper than a short wade, jumping swims up; on the ground in shallow water it still jumps.
        const bool shallow = waterDepth <= kJumpOutOfWaterDepth;
        if (!swimming || (onGround && shallow)) {
            if ((onGround || (swimming && shallow)) && jumpDelay == 0) {
                velocity.y = std::max(kJumpPower, velocity.y);
                if (isSprinting) {
                    velocity.x += std::cos(static_cast<double>(current.yaw)) * kSprintJumpBoost;
                    velocity.z += std::sin(static_cast<double>(current.yaw)) * kSprintJumpBoost;
                }
                jumpDelay = kJumpDelayTicks;
            }
        } else {
            velocity.y += kSwimUp;
        }
    } else {
        jumpDelay = 0;
    }

    // Accelerate, move, then apply friction and gravity, as the game does.
    bool blockedHorizontally = false;
    bool blockedBelow = false;
    if (isFlying) {
        accelerate(static_cast<float>(isSprinting ? 2.0 * kFlySpeed : kFlySpeed), static_cast<float>(strafe), static_cast<float>(ahead));
        const double pushedY = velocity.y;
        moveBody(velocity, isSolid, blockedHorizontally, blockedBelow);
        velocity.x *= kAirFriction;
        velocity.z *= kAirFriction;
        velocity.y = pushedY * kFlyVerticalDrag;
    } else if (swimming) {
        if (swimSprint) {
            // Swimming turns the body towards where the view points, up and down.
            const double lookY = std::sin(static_cast<double>(current.pitch));
            const bool waterAbove = around.waterHeight && around.waterHeight(blockAt(feet.x), blockAt(feet.y + 0.9), blockAt(feet.z)) > 0.0;
            if (lookY <= 0.0 || input.jump || waterAbove)
                velocity.y += (lookY - velocity.y) * (lookY < -0.2 ? kSwimSteerDown : kSwimSteerLevel);
        }
        accelerate(static_cast<float>(kWaterAcceleration), static_cast<float>(strafe), static_cast<float>(ahead));
        const double startY = feet.y;
        moveBody(velocity, isSolid, blockedHorizontally, blockedBelow);
        const double drag = isSprinting ? kWaterSprintDrag : kWaterDrag;
        velocity.x *= drag;
        velocity.z *= drag;
        // Gravity pulls a little in water, not on a swimmer.
        velocity.y = velocity.y * kWaterVerticalDrag - (isSprinting ? 0.0 : kWaterGravity);
        // Pushing against the bank with room above it lifts the player out.
        if (blockedHorizontally &&
            !collides({ feet.x + velocity.x, feet.y + velocity.y + kClimbOutHeight - (feet.y - startY), feet.z + velocity.z }, bodyHeight(),
                      isSolid))
            velocity.y = kClimbOutSpeed;
    } else {
        // The block under the feet decides how slippery the ground is: the slower the speed dies, the
        // slower it also builds up (the factor is 1 for the usual 0.6).
        double slipperiness = kBlockFriction;
        if (onGround && around.friction)
            slipperiness = static_cast<double>(around.friction(blockAt(feet.x), blockAt(feet.y - 0.500001), blockAt(feet.z)));
        const double friction = (onGround ? slipperiness : 1.0) * kAirFriction;
        const double groundSpeed =
            kWalkSpeed * (isSprinting ? kSprintFactor : 1.0) * (0.21600002 / (slipperiness * slipperiness * slipperiness));
        const double airSpeed = isSprinting ? kSprintAirAcceleration : kAirAcceleration;
        accelerate(static_cast<float>(onGround ? groundSpeed : airSpeed), static_cast<float>(strafe), static_cast<float>(ahead));

        glm::dvec3 wanted = velocity;
        if (isSneaking && onGround && wanted.y <= 0.0)
            wanted = keepOnEdge(wanted, isSolid);
        moveBody(wanted, isSolid, blockedHorizontally, blockedBelow);
        velocity.x *= friction;
        velocity.z *= friction;
        velocity.y = (velocity.y - kGravity) * kVerticalDrag;
    }

    onGround = blockedBelow;
    horizontalCollision = blockedHorizontally;
    clampToWorld();
    updateEyes();
}

void Player::updateEyes()
{
    const double target = isSneaking ? kSneakingEyes : kStandingEyes;
    eyeHeight += (target - eyeHeight) * 0.5;
    current.position = feet + glm::dvec3(0.0, eyeHeight, 0.0);
}

void Player::clampToWorld()
{
    using namespace Engine::Voxel;
    constexpr double border = static_cast<double>(WorldBorderBlocks);
    feet.x = std::clamp(feet.x, -border + kHalfWidth, border - kHalfWidth);
    feet.z = std::clamp(feet.z, -border + kHalfWidth, border - kHalfWidth);

    const double lowest = static_cast<double>(WorldMinY);
    const double highest = static_cast<double>(WorldMaxY) + 1.0 - bodyHeight();
    if (feet.y < lowest) {
        feet.y = lowest;
        velocity.y = 0.0;
        onGround = true;
    } else if (feet.y > highest) {
        feet.y = highest;
        velocity.y = std::min(velocity.y, 0.0);
    }
}

}  // namespace Game
