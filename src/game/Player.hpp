#pragma once

#include "engine/platform/KeyPress.hpp"
#include "engine/voxel/BlockShape.hpp"
#include "engine/voxel/Fluids.hpp"
#include "engine/voxel/VoxelTypes.hpp"

#include <cmath>
#include <functional>
#include <glm/glm.hpp>

namespace Game {
inline constexpr float kVerticalFovDegrees = 70.0f;
inline constexpr float kNearPlane = 0.1f;
inline constexpr float kFarPlane = 2000.0f;

struct Pose {
    glm::dvec3 position{ 0.0 };
    float yaw = 0.0f;
    float pitch = 0.0f;

    glm::vec3 forward() const;
    glm::vec3 right() const;
    glm::vec3 up() const;
    glm::mat4 viewMatrix(const glm::dvec3& renderOrigin) const;
};

Pose interpolate(const Pose& from, const Pose& to, float t);
glm::mat4 projectionMatrix(float aspect, float verticalFovDegrees = kVerticalFovDegrees);

struct MoveInput {
    bool forward = false;
    bool back = false;
    bool left = false;
    bool right = false;
    bool jump = false;
    bool sneak = false;
    bool sprint = false;
};

class Player {
   public:
    using SolidQuery = std::function<bool(int x, int y, int z)>;
    using BoxQuery = std::function<Engine::Voxel::BoxList(int x, int y, int z)>;
    using WaterHeightQuery = std::function<double(int x, int y, int z)>;
    using WaterFlowQuery = std::function<Engine::Voxel::WaterFlow(int x, int y, int z)>;
    using FrictionQuery = std::function<float(int x, int y, int z)>;

    struct Surroundings {
        SolidQuery isSolid;
        BoxQuery boxes;
        SolidQuery climbable;
        WaterHeightQuery waterHeight;
        WaterFlowQuery waterFlow;
        FrictionQuery friction;
    };

    static constexpr float kTickSeconds = 1.0f / 20.0f;

    void spawn(const glm::dvec3& eyePosition, float yaw, float pitch, bool flying = false);
    void unstick(const SolidQuery& isSolid);
    void unstick(const BoxQuery& boxes);
    void look(double dx, double dy);
    void allow(bool mayFly, bool maySprint) noexcept;
    void push(const glm::dvec3& perSecond) noexcept;
    void setFlying(bool fly) noexcept { isFlying = fly && flightAllowed; }
    double landedFrom() const noexcept { return landing; }
    bool jumped() const noexcept { return leapt; }
    void tick(const MoveInput& input, const Surroundings& around);
    void tick(const MoveInput& input, const SolidQuery& isSolid, const SolidQuery& isWater = {});

    const Pose& pose() const noexcept { return current; }
    Pose poseAt(float t) const;
    glm::dvec3 feetAt(float t) const;
    glm::dvec3 standingEyes() const;

    bool grounded() const noexcept { return onGround; }
    bool inWater() const noexcept { return swimming; }
    bool eyesInWater() const noexcept { return eyesUnderwater; }
    bool swimSprinting() const noexcept { return swimSprint; }
    bool flying() const noexcept { return isFlying; }
    bool sneaking() const noexcept { return isSneaking; }
    bool sprinting() const noexcept { return isSprinting; }
    float horizontalSpeed() const { return static_cast<float>(std::hypot(moved.x, moved.z)) / kTickSeconds; }
    float verticalSpeed() const noexcept { return static_cast<float>(moved.y) / kTickSeconds; }
    glm::vec3 velocityPerSecond() const noexcept { return glm::vec3(moved) / kTickSeconds; }
    bool occupies(Engine::Voxel::Int3 cell) const;
    bool intersects(Engine::Voxel::Int3 cell, const Engine::Voxel::BoxList& boxes) const;
    bool climbing() const noexcept { return onLadder; }
    double bodyHeight() const noexcept;
    glm::dvec3 feetPosition() const noexcept { return feet; }

   private:
    bool collides(const glm::dvec3& feetPosition, double height, const BoxQuery& boxes) const;
    bool collidesAt(const glm::dvec3& offset, const BoxQuery& boxes) const;
    double clearDistance(int axis, double distance, const BoxQuery& boxes) const;
    void moveBody(glm::dvec3 wanted, const BoxQuery& boxes, bool& blockedHorizontally, bool& blockedBelow);
    glm::dvec3 keepOnEdge(glm::dvec3 wanted, const BoxQuery& boxes) const;
    void accelerate(float speed, float strafe, float ahead);
    struct WaterContact {
        double height = 0.0;
        glm::dvec3 push{ 0.0 };
    };
    WaterContact touchWater(const Surroundings& around) const;
    void clampToWorld();
    void updateEyes();

    Pose current;
    glm::dvec3 feet{ 0.0 };
    glm::dvec3 velocity{ 0.0 };
    glm::dvec3 moved{ 0.0 };
    glm::dvec3 previousEye{ 0.0 };
    glm::dvec3 previousFeet{ 0.0 };
    double eyeHeight = 1.62;
    double stepLag = 0.0;
    bool onGround = false;
    bool swimming = false;
    bool eyesUnderwater = false;
    bool swimSprint = false;
    double waterDepth = 0.0;
    bool isFlying = false;
    bool isSneaking = false;
    bool isSprinting = false;
    bool horizontalCollision = false;
    bool onLadder = false;
    bool flightAllowed = true;
    bool sprintAllowed = true;
    bool leapt = false;
    double fallen = 0.0;
    double landing = 0.0;
    int jumpDelay = 0;
    int flyTapTimer = 0;
    int sprintTapTimer = 0;
    Engine::Platform::KeyPress jumpPress;
    Engine::Platform::KeyPress forwardPress;
};
}
