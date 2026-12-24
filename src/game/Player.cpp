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
constexpr double kHalfWidth = 0.30;
constexpr double kStandingHeight = 1.8;
constexpr double kSneakingHeight = 1.5;
constexpr double kStandingEyes = 1.62;
constexpr double kSneakingEyes = 1.27;
constexpr double kEpsilon = 1.0e-7;
constexpr double kStepHeight = 0.6;
constexpr double kLadderSpeed = 0.15;
constexpr double kLadderClimb = 0.2;

constexpr double kGravity = 0.08;
constexpr double kVerticalDrag = 0.98;
constexpr double kJumpPower = 0.42;
constexpr double kSprintJumpBoost = 0.2;
constexpr int kJumpDelayTicks = 10;
constexpr double kBlockFriction = 0.6;
constexpr double kAirFriction = 0.91;
constexpr double kWalkSpeed = 0.1;
constexpr double kSprintFactor = 1.3;
constexpr double kAirAcceleration = 0.02;
constexpr double kSprintAirAcceleration = 0.026;
constexpr double kInputScale = 0.98;
constexpr double kSneakInputScale = 0.3;
constexpr double kStopBelow = 0.003;
constexpr double kWaterAcceleration = 0.02;
constexpr double kWaterDrag = 0.8;
constexpr double kWaterSprintDrag = 0.9;
constexpr double kWaterVerticalDrag = 0.8;
constexpr double kWaterGravity = kGravity / 16.0;
constexpr double kSwimUp = 0.04;
constexpr double kClimbOutSpeed = 0.3;
constexpr double kClimbOutHeight = 0.6;
constexpr double kCurrentPush = 0.014;
constexpr double kCurrentMinimumPush = 0.0045;
constexpr double kJumpOutOfWaterDepth = 0.4;
constexpr double kSwimSteerLevel = 0.06;
constexpr double kSwimSteerDown = 0.085;
constexpr double kEyeSurfaceMargin = 1.0 / 9.0;
constexpr double kFlySpeed = 0.05;
constexpr double kFlyVerticalPush = 3.0 * kFlySpeed;
constexpr double kFlyVerticalDrag = 0.6;
constexpr int kDoubleTapTicks = 7;
constexpr double kStepSettle = 0.45;

constexpr float kMouseSensitivity = 0.0025f;
constexpr float kMaxPitch = 1.55f;
constexpr glm::vec3 kUp{ 0.0f, 1.0f, 0.0f };

int blockAt(double coordinate)
{
    return static_cast<int>(std::floor(coordinate));
}

double shorten(double distance)
{
    constexpr double step = 0.05;
    if (distance < step && distance >= -step)
        return 0.0;
    return distance > 0.0 ? distance - step : distance + step;
}
}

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
    const auto angle = [t](float a, float b) { return a + std::remainder(b - a, 2.0f * std::numbers::pi_v<float>) * t; };
    return { glm::mix(from.position, to.position, static_cast<double>(t)), angle(from.yaw, to.yaw), angle(from.pitch, to.pitch) };
}

glm::mat4 projectionMatrix(float aspect, float verticalFovDegrees)
{
    glm::mat4 projection = glm::perspectiveRH_ZO(glm::radians(verticalFovDegrees), aspect, kNearPlane, kFarPlane);
    projection[1][1] *= -1.0f;
    return projection;
}

void Player::spawn(const glm::dvec3& eyePosition, float yaw, float pitch, bool flying)
{
    eyeHeight = kStandingEyes;
    feet = eyePosition - glm::dvec3(0.0, eyeHeight, 0.0);
    previousEye = eyePosition;
    previousFeet = feet;
    current = { eyePosition, yaw, std::clamp(pitch, -kMaxPitch, kMaxPitch) };
    velocity = moved = glm::dvec3(0.0);
    onGround = !flying;
    swimming = isSneaking = isSprinting = horizontalCollision = false;
    isFlying = flying;
    jumpDelay = flyTapTimer = sprintTapTimer = 0;
    stepLag = 0.0;
    fallen = landing = 0.0;
    leapt = false;
    jumpPress = {};
    forwardPress = {};
}

double Player::bodyHeight() const noexcept
{
    return isSneaking ? kSneakingHeight : kStandingHeight;
}

namespace {
Player::BoxQuery fullCubes(const Player::SolidQuery& isSolid)
{
    return [isSolid](int x, int y, int z) {
        Engine::Voxel::BoxList boxes;
        if (isSolid(x, y, z))
            boxes.add(0, 0, 0, 16, 16, 16);
        return boxes;
    };
}
}

void Player::unstick(const SolidQuery& isSolid)
{
    unstick(fullCubes(isSolid));
}

void Player::unstick(const BoxQuery& boxes)
{
    while (collides(feet, bodyHeight(), boxes) && feet.y + 1.0 <= static_cast<double>(Engine::Voxel::WorldMaxY))
        feet.y += 1.0;
    current.position = previousEye = feet + glm::dvec3(0.0, eyeHeight, 0.0);
    previousFeet = feet;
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

glm::dvec3 Player::feetAt(float t) const
{
    return glm::mix(previousFeet, feet, static_cast<double>(std::clamp(t, 0.0f, 1.0f)));
}

glm::dvec3 Player::standingEyes() const
{
    return feet + glm::dvec3(0.0, kStandingEyes, 0.0);
}

bool Player::occupies(Engine::Voxel::Int3 cell) const
{
    const auto overlaps = [](double low, double high, int block) { return low + kEpsilon < block + 1 && high - kEpsilon > block; };
    return overlaps(feet.x - kHalfWidth, feet.x + kHalfWidth, cell.x) && overlaps(feet.y, feet.y + bodyHeight(), cell.y) &&
           overlaps(feet.z - kHalfWidth, feet.z + kHalfWidth, cell.z);
}

bool Player::intersects(Engine::Voxel::Int3 cell, const Engine::Voxel::BoxList& boxes) const
{
    const auto overlaps = [](double low, double high, double boxLow, double boxHigh) {
        return low + kEpsilon < boxHigh && high - kEpsilon > boxLow;
    };
    for (const Engine::Voxel::Box& box : boxes) {
        if (overlaps(feet.x - kHalfWidth, feet.x + kHalfWidth, cell.x + box.x0 / 16.0, cell.x + box.x1 / 16.0) &&
            overlaps(feet.y, feet.y + bodyHeight(), cell.y + box.y0 / 16.0, cell.y + box.y1 / 16.0) &&
            overlaps(feet.z - kHalfWidth, feet.z + kHalfWidth, cell.z + box.z0 / 16.0, cell.z + box.z1 / 16.0))
            return true;
    }
    return false;
}

bool Player::collides(const glm::dvec3& at, double height, const BoxQuery& boxes) const
{
    const int minX = blockAt(at.x - kHalfWidth + kEpsilon);
    const int maxX = blockAt(at.x + kHalfWidth - kEpsilon);
    const int minY = blockAt(at.y + kEpsilon) - 1;
    const int maxY = blockAt(at.y + height - kEpsilon);
    const int minZ = blockAt(at.z - kHalfWidth + kEpsilon);
    const int maxZ = blockAt(at.z + kHalfWidth - kEpsilon);
    const auto overlaps = [](double low, double high, double boxLow, double boxHigh) {
        return low + kEpsilon < boxHigh && high - kEpsilon > boxLow;
    };
    for (int y = minY; y <= maxY; ++y) {
        for (int z = minZ; z <= maxZ; ++z) {
            for (int x = minX; x <= maxX; ++x) {
                for (const Engine::Voxel::Box& box : boxes(x, y, z)) {
                    if (overlaps(at.x - kHalfWidth, at.x + kHalfWidth, x + box.x0 / 16.0, x + box.x1 / 16.0) &&
                        overlaps(at.y, at.y + height, y + box.y0 / 16.0, y + box.y1 / 16.0) &&
                        overlaps(at.z - kHalfWidth, at.z + kHalfWidth, z + box.z0 / 16.0, z + box.z1 / 16.0))
                        return true;
                }
            }
        }
    }
    return false;
}

bool Player::collidesAt(const glm::dvec3& offset, const BoxQuery& boxes) const
{
    return collides(feet + offset, bodyHeight(), boxes);
}

double Player::clearDistance(int axis, double distance, const BoxQuery& boxes) const
{
    if (distance == 0.0)
        return 0.0;
    const std::array<double, 3> low{ feet.x - kHalfWidth, feet.y, feet.z - kHalfWidth };
    const std::array<double, 3> high{ feet.x + kHalfWidth, feet.y + bodyHeight(), feet.z + kHalfWidth };
    const auto a = static_cast<std::size_t>(axis);
    const auto b = static_cast<std::size_t>((axis + 1) % 3);
    const auto c = static_cast<std::size_t>((axis + 2) % 3);
    const std::array<int, 3> lowCell{ blockAt(low[0] + kEpsilon), blockAt(low[1] + kEpsilon) - 1, blockAt(low[2] + kEpsilon) };
    const std::array<int, 3> highCell{ blockAt(high[0] - kEpsilon), blockAt(high[1] - kEpsilon), blockAt(high[2] - kEpsilon) };

    std::array<int, 3> from = lowCell;
    std::array<int, 3> to = highCell;
    if (distance > 0.0) {
        from[a] = blockAt(high[a] - kEpsilon);
        to[a] = blockAt(high[a] + distance + kEpsilon);
    } else {
        from[a] = blockAt(low[a] + distance - kEpsilon);
        to[a] = blockAt(low[a] + kEpsilon);
    }
    if (axis == 1)
        from[1] -= 1;

    const auto overlaps = [](double lowEdge, double highEdge, double boxLow, double boxHigh) {
        return lowEdge + kEpsilon < boxHigh && highEdge - kEpsilon > boxLow;
    };
    double result = distance;
    std::array<int, 3> cell{};
    for (cell[2] = from[2]; cell[2] <= to[2]; ++cell[2]) {
        for (cell[1] = from[1]; cell[1] <= to[1]; ++cell[1]) {
            for (cell[0] = from[0]; cell[0] <= to[0]; ++cell[0]) {
                for (const Engine::Voxel::Box& box : boxes(cell[0], cell[1], cell[2])) {
                    const std::array<double, 3> boxLow{ cell[0] + box.x0 / 16.0, cell[1] + box.y0 / 16.0, cell[2] + box.z0 / 16.0 };
                    const std::array<double, 3> boxHigh{ cell[0] + box.x1 / 16.0, cell[1] + box.y1 / 16.0, cell[2] + box.z1 / 16.0 };
                    if (!overlaps(low[b], high[b], boxLow[b], boxHigh[b]) || !overlaps(low[c], high[c], boxLow[c], boxHigh[c]))
                        continue;
                    if (distance > 0.0 && boxLow[a] >= high[a] - kEpsilon)
                        result = std::max(0.0, std::min(result, boxLow[a] - high[a]));
                    else if (distance < 0.0 && boxHigh[a] <= low[a] + kEpsilon)
                        result = std::min(0.0, std::max(result, boxHigh[a] - low[a]));
                }
            }
        }
    }
    return result;
}

glm::dvec3 Player::keepOnEdge(glm::dvec3 wanted, const BoxQuery& boxes) const
{
    const auto falls = [&](double dx, double dz) { return !collidesAt({ dx, -kStepHeight, dz }, boxes); };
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

void Player::moveBody(glm::dvec3 wanted, const BoxQuery& boxes, bool& blockedHorizontally, bool& blockedBelow)
{
    const glm::dvec3 asked = wanted;
    const glm::dvec3 startedAt = feet;
    const bool mayStep = onGround && asked.y <= 0.0 && !isFlying;
    const double dy = clearDistance(1, wanted.y, boxes);
    feet.y += dy;
    blockedBelow = asked.y < 0.0 && dy != asked.y;
    if (dy != asked.y)
        velocity.y = 0.0;

    blockedHorizontally = false;
    const std::array<int, 2> order = std::abs(asked.x) >= std::abs(asked.z) ? std::array<int, 2>{ 0, 2 } : std::array<int, 2>{ 2, 0 };
    for (const int axis : order) {
        const double travelled = clearDistance(axis, asked[axis], boxes);
        if (travelled != asked[axis] && mayStep) {
            const double baseY = feet.y;
            const double rise = clearDistance(1, kStepHeight, boxes);
            if (rise > kEpsilon) {
                feet.y = baseY + rise;
                const double steppedAcross = clearDistance(axis, asked[axis], boxes);
                if (std::abs(steppedAcross) > std::abs(travelled) + kEpsilon) {
                    feet[axis] += steppedAcross;
                    feet.y += clearDistance(1, -rise, boxes);
                    blockedBelow = true;
                    stepLag += feet.y - baseY;
                    if (steppedAcross != asked[axis]) {
                        blockedHorizontally = true;
                        velocity[axis] = 0.0;
                    }
                    continue;
                }
                feet.y = baseY;
            }
        }
        feet[axis] += travelled;
        if (travelled != asked[axis]) {
            blockedHorizontally = true;
            velocity[axis] = 0.0;
        }
    }
    moved = feet - startedAt;
}

void Player::accelerate(float speed, float strafe, float ahead)
{
    const double lengthSquared = static_cast<double>(strafe) * strafe + static_cast<double>(ahead) * ahead;
    if (lengthSquared < 1.0e-7)
        return;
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
        if (std::abs(velocity.x) < kStopBelow && std::abs(velocity.z) < kStopBelow && glm::length(drift) < kCurrentMinimumPush)
            drift = glm::normalize(drift) * kCurrentMinimumPush;
        contact.push = drift;
    }
    return contact;
}

void Player::tick(const MoveInput& input, const Surroundings& around)
{
    const BoxQuery boxes = around.boxes ? around.boxes : fullCubes(around.isSolid);
    previousEye = current.position;
    previousFeet = feet;

    if (onGround && isFlying)
        isFlying = false;
    if (flyTapTimer > 0)
        --flyTapTimer;
    if (jumpPress(input.jump)) {
        if (flyTapTimer > 0 && flightAllowed) {
            isFlying = !isFlying;
            flyTapTimer = 0;
        } else {
            flyTapTimer = kDoubleTapTicks;
        }
    }

    for (int axis = 0; axis < 3; ++axis)
        if (std::abs(velocity[axis]) < kStopBelow)
            velocity[axis] = 0.0;

    const WaterContact contact = touchWater(around);
    swimming = !isFlying && contact.height > 0.0;
    waterDepth = swimming ? contact.height : 0.0;
    if (swimming)
        velocity += contact.push;
    eyesUnderwater = false;
    if (swimming && around.waterHeight) {
        const double eyeLevel = feet.y + eyeHeight - kEyeSurfaceMargin;
        const int eyeBlock = blockAt(eyeLevel);
        eyesUnderwater = static_cast<double>(eyeBlock) + around.waterHeight(blockAt(feet.x), eyeBlock, blockAt(feet.z)) > eyeLevel;
    }

    const bool wantsSneak = input.sneak && !isFlying;
    if (wantsSneak && !isSneaking) {
        isSneaking = true;
    } else if (!wantsSneak && isSneaking && !collides(feet, kStandingHeight, boxes)) {
        isSneaking = false;
    }

    const bool wading = swimming && !eyesUnderwater;
    const bool movingForward = input.forward && !input.back;
    if (sprintTapTimer > 0)
        --sprintTapTimer;
    bool wantsSprint = input.sprint && sprintAllowed;
    if (forwardPress(input.forward)) {
        wantsSprint |= sprintTapTimer > 0 && sprintAllowed;
        sprintTapTimer = kDoubleTapTicks;
    }
    if (!isSprinting && wantsSprint && movingForward && !isSneaking && !wading)
        isSprinting = true;
    if (isSprinting && (!sprintAllowed || !movingForward || isSneaking || horizontalCollision || wading))
        isSprinting = false;
    swimSprint = swimming && isSprinting && (swimSprint || eyesUnderwater);

    double strafe = (input.right ? 1.0 : 0.0) - (input.left ? 1.0 : 0.0);
    double ahead = (input.forward ? 1.0 : 0.0) - (input.back ? 1.0 : 0.0);
    if (isSneaking) {
        strafe *= kSneakInputScale;
        ahead *= kSneakInputScale;
    }
    strafe *= kInputScale;
    ahead *= kInputScale;

    leapt = false;
    if (jumpDelay > 0)
        --jumpDelay;
    if (isFlying) {
        if (input.sneak)
            velocity.y -= kFlyVerticalPush;
        if (input.jump)
            velocity.y += kFlyVerticalPush;
    } else if (input.jump) {
        const bool shallow = waterDepth <= kJumpOutOfWaterDepth;
        if (!swimming || (onGround && shallow)) {
            if ((onGround || (swimming && shallow)) && jumpDelay == 0) {
                velocity.y = std::max(kJumpPower, velocity.y);
                leapt = true;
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

    bool blockedHorizontally = false;
    bool blockedBelow = false;
    onLadder = false;
    if (isFlying) {
        accelerate(static_cast<float>(isSprinting ? 2.0 * kFlySpeed : kFlySpeed), static_cast<float>(strafe), static_cast<float>(ahead));
        const double pushedY = velocity.y;
        moveBody(velocity, boxes, blockedHorizontally, blockedBelow);
        velocity.x *= kAirFriction;
        velocity.z *= kAirFriction;
        velocity.y = pushedY * kFlyVerticalDrag;
    } else if (swimming) {
        if (swimSprint) {
            const double lookY = std::sin(static_cast<double>(current.pitch));
            const bool waterAbove = around.waterHeight && around.waterHeight(blockAt(feet.x), blockAt(feet.y + 0.9), blockAt(feet.z)) > 0.0;
            if (lookY <= 0.0 || input.jump || waterAbove)
                velocity.y += (lookY - velocity.y) * (lookY < -0.2 ? kSwimSteerDown : kSwimSteerLevel);
        }
        accelerate(static_cast<float>(kWaterAcceleration), static_cast<float>(strafe), static_cast<float>(ahead));
        const double startY = feet.y;
        moveBody(velocity, boxes, blockedHorizontally, blockedBelow);
        const double drag = isSprinting ? kWaterSprintDrag : kWaterDrag;
        velocity.x *= drag;
        velocity.z *= drag;
        velocity.y = velocity.y * kWaterVerticalDrag - (isSprinting ? 0.0 : kWaterGravity);
        if (blockedHorizontally &&
            !collides({ feet.x + velocity.x, feet.y + velocity.y + kClimbOutHeight - (feet.y - startY), feet.z + velocity.z }, bodyHeight(),
                      boxes))
            velocity.y = kClimbOutSpeed;
    } else {
        double slipperiness = kBlockFriction;
        if (onGround && around.friction)
            slipperiness = static_cast<double>(around.friction(blockAt(feet.x), blockAt(feet.y - 0.500001), blockAt(feet.z)));
        const double friction = (onGround ? slipperiness : 1.0) * kAirFriction;
        const double groundSpeed =
            kWalkSpeed * (isSprinting ? kSprintFactor : 1.0) * (0.21600002 / (slipperiness * slipperiness * slipperiness));
        const double airSpeed = isSprinting ? kSprintAirAcceleration : kAirAcceleration;
        accelerate(static_cast<float>(onGround ? groundSpeed : airSpeed), static_cast<float>(strafe), static_cast<float>(ahead));

        onLadder = around.climbable && around.climbable(blockAt(feet.x), blockAt(feet.y + kEpsilon), blockAt(feet.z));
        if (onLadder) {
            velocity.x = std::clamp(velocity.x, -kLadderSpeed, kLadderSpeed);
            velocity.z = std::clamp(velocity.z, -kLadderSpeed, kLadderSpeed);
            velocity.y = std::max(velocity.y, -kLadderSpeed);
            if (isSneaking)
                velocity.y = std::max(velocity.y, 0.0);
            if (horizontalCollision || input.jump)
                velocity.y = kLadderClimb;
        }
        glm::dvec3 wanted = velocity;
        if (isSneaking && onGround && wanted.y <= 0.0)
            wanted = keepOnEdge(wanted, boxes);
        moveBody(wanted, boxes, blockedHorizontally, blockedBelow);
        velocity.x *= friction;
        velocity.z *= friction;
        velocity.y = (velocity.y - kGravity) * kVerticalDrag;
    }

    landing = 0.0;
    if (isFlying || swimming || onLadder) {
        fallen = 0.0;
    } else {
        fallen += std::max(0.0, -moved.y);
        if (blockedBelow) {
            landing = fallen;
            fallen = 0.0;
        }
    }
    onGround = blockedBelow;
    horizontalCollision = blockedHorizontally;
    clampToWorld();
    updateEyes();
}

void Player::allow(bool mayFly, bool maySprint) noexcept
{
    flightAllowed = mayFly;
    sprintAllowed = maySprint;
    isFlying = isFlying && mayFly;
}

void Player::push(const glm::dvec3& perSecond) noexcept
{
    velocity.x = 0.5 * velocity.x + perSecond.x * kTickSeconds;
    velocity.z = 0.5 * velocity.z + perSecond.z * kTickSeconds;
    velocity.y = std::max(velocity.y, perSecond.y * kTickSeconds);
    onGround = false;
}

void Player::updateEyes()
{
    const double target = isSneaking ? kSneakingEyes : kStandingEyes;
    eyeHeight += (target - eyeHeight) * 0.5;
    stepLag *= kStepSettle;
    current.position = feet + glm::dvec3(0.0, eyeHeight - stepLag, 0.0);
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
}
