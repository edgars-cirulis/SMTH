#pragma once

#include "engine/platform/KeyPress.hpp"

#include <functional>
#include <glm/glm.hpp>

namespace Game {

inline constexpr float kVerticalFovDegrees = 70.0f;
inline constexpr float kNearPlane = 0.1f;
inline constexpr float kFarPlane = 2000.0f;

// Position of the eyes in world blocks and view direction in radians. Doubles
// keep movement stable all the way to the world border.
struct Pose {
    glm::dvec3 position{ 0.0 };
    float yaw = 0.0f;
    float pitch = 0.0f;

    glm::vec3 forward() const;
    glm::vec3 right() const;
    glm::vec3 up() const;
    // Relative to renderOrigin, which keeps the float matrices precise.
    glm::mat4 viewMatrix(const glm::dvec3& renderOrigin) const;
};

Pose interpolate(const Pose& from, const Pose& to, float t);
// Vulkan clip space: y points down, depth is [0, 1].
glm::mat4 projectionMatrix(float aspect);

struct MoveInput {
    bool forward = false;
    bool back = false;
    bool left = false;
    bool right = false;
    bool jump = false;
    bool sprint = false;
    double lookX = 0.0;  // Mouse movement in screen units.
    double lookY = 0.0;
};

// First-person walking: acceleration, gravity, jumping and collision against
// the voxel grid, one axis at a time.
class Player {
   public:
    using SolidQuery = std::function<bool(int x, int y, int z)>;

    // Puts the player at eyePosition, on the ground and at rest.
    void spawn(const glm::dvec3& eyePosition, float yaw, float pitch);
    // One simulation step. dt must be short enough to move under half a block.
    void update(const MoveInput& input, float dt, const SolidQuery& isSolid);

    const Pose& pose() const noexcept { return current; }
    bool grounded() const noexcept { return onGround; }
    float horizontalSpeed() const { return glm::length(horizontalVelocity); }
    float verticalSpeed() const noexcept { return verticalVelocity; }

   private:
    bool collides(const SolidQuery& isSolid) const;
    // Moves along one axis (0 = x, 1 = y, 2 = z) unless that would collide.
    bool tryMove(int axis, double distance, const SolidQuery& isSolid);
    void clampToWorld();

    Pose current;
    glm::vec3 horizontalVelocity{ 0.0f };
    float verticalVelocity = 0.0f;
    bool onGround = false;
    Engine::Platform::KeyPress jumpPress;
};

}  // namespace Game
