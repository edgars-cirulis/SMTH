#include "Player.hpp"

#include "engine/voxel/VoxelTypes.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace Game {

namespace {

constexpr double kRadius = 0.30;
constexpr double kEyeHeight = 1.62;
constexpr double kHeadRoom = 0.18;  // Above the eyes.
constexpr double kCollisionEpsilon = 0.0001;
constexpr float kWalkSpeed = 4.3f;
constexpr float kSprintSpeed = 7.0f;
constexpr float kGroundAcceleration = 32.0f;
constexpr float kAirAcceleration = 9.0f;
constexpr float kGravity = 26.0f;
constexpr float kTerminalVelocity = 55.0f;
constexpr float kJumpVelocity = 8.2f;
constexpr float kMouseSensitivity = 0.0025f;
constexpr float kMaxPitch = 1.55f;
constexpr float kMaxStepSeconds = 1.0f / 30.0f;
constexpr glm::vec3 kUp{ 0.0f, 1.0f, 0.0f };

int blockAt(double coordinate)
{
    return static_cast<int>(std::floor(coordinate));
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

glm::mat4 projectionMatrix(float aspect)
{
    glm::mat4 projection = glm::perspectiveRH_ZO(glm::radians(kVerticalFovDegrees), aspect, kNearPlane, kFarPlane);
    projection[1][1] *= -1.0f;
    return projection;
}

void Player::spawn(const glm::dvec3& eyePosition, float yaw, float pitch)
{
    current = { eyePosition, yaw, std::clamp(pitch, -kMaxPitch, kMaxPitch) };
    horizontalVelocity = glm::vec3(0.0f);
    verticalVelocity = 0.0f;
    onGround = true;
    jumpPress = {};
}

bool Player::collides(const SolidQuery& isSolid) const
{
    const glm::dvec3& eyes = current.position;
    const int minX = blockAt(eyes.x - kRadius + kCollisionEpsilon);
    const int maxX = blockAt(eyes.x + kRadius - kCollisionEpsilon);
    const int minY = blockAt(eyes.y - kEyeHeight + kCollisionEpsilon);
    const int maxY = blockAt(eyes.y + kHeadRoom - kCollisionEpsilon);
    const int minZ = blockAt(eyes.z - kRadius + kCollisionEpsilon);
    const int maxZ = blockAt(eyes.z + kRadius - kCollisionEpsilon);

    for (int y = minY; y <= maxY; ++y)
        for (int z = minZ; z <= maxZ; ++z)
            for (int x = minX; x <= maxX; ++x)
                if (isSolid(x, y, z))
                    return true;
    return false;
}

bool Player::tryMove(int axis, double distance, const SolidQuery& isSolid)
{
    current.position[axis] += distance;
    if (!collides(isSolid))
        return true;
    current.position[axis] -= distance;
    return false;
}

void Player::update(const MoveInput& input, float dt, const SolidQuery& isSolid)
{
    dt = std::min(dt, kMaxStepSeconds);
    if (dt <= 0.0f)
        return;

    current.yaw += static_cast<float>(input.lookX) * kMouseSensitivity;
    current.pitch = std::clamp(current.pitch - static_cast<float>(input.lookY) * kMouseSensitivity, -kMaxPitch, kMaxPitch);

    const glm::vec3 ahead = glm::normalize(glm::vec3{ std::cos(current.yaw), 0.0f, std::sin(current.yaw) });
    const glm::vec3 side = glm::normalize(glm::cross(ahead, kUp));
    glm::vec3 wish{ 0.0f };
    if (input.forward)
        wish += ahead;
    if (input.back)
        wish -= ahead;
    if (input.right)
        wish += side;
    if (input.left)
        wish -= side;
    const float wishLength2 = glm::dot(wish, wish);
    if (wishLength2 > 1.0e-6f)
        wish *= glm::inversesqrt(wishLength2);

    const glm::vec3 targetVelocity = wish * (input.sprint ? kSprintSpeed : kWalkSpeed);
    const float acceleration = onGround ? kGroundAcceleration : kAirAcceleration;
    horizontalVelocity += (targetVelocity - horizontalVelocity) * std::clamp(acceleration * dt, 0.0f, 1.0f);

    if (jumpPress(input.jump) && onGround)
        verticalVelocity = kJumpVelocity;

    if (!tryMove(0, static_cast<double>(horizontalVelocity.x * dt), isSolid))
        horizontalVelocity.x = 0.0f;
    if (!tryMove(2, static_cast<double>(horizontalVelocity.z * dt), isSolid))
        horizontalVelocity.z = 0.0f;

    onGround = false;
    verticalVelocity = std::max(verticalVelocity - kGravity * dt, -kTerminalVelocity);
    if (!tryMove(1, static_cast<double>(verticalVelocity * dt), isSolid)) {
        onGround = verticalVelocity < 0.0f;
        verticalVelocity = 0.0f;
    }

    clampToWorld();
}

void Player::clampToWorld()
{
    using namespace Engine::Voxel;
    constexpr double border = static_cast<double>(WorldBorderBlocks);
    glm::dvec3& position = current.position;
    position.x = std::clamp(position.x, -border + kRadius, border - kRadius);
    position.z = std::clamp(position.z, -border + kRadius, border - kRadius);

    constexpr double lowest = static_cast<double>(WorldMinY) + kEyeHeight;
    constexpr double highest = static_cast<double>(WorldMaxY) - kHeadRoom;
    if (position.y < lowest) {
        position.y = lowest;
        verticalVelocity = 0.0f;
        onGround = true;
    } else if (position.y > highest) {
        position.y = highest;
        verticalVelocity = std::min(verticalVelocity, 0.0f);
    }
}

}  // namespace Game
