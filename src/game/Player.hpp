#pragma once

#include "engine/platform/KeyPress.hpp"
#include "engine/voxel/Fluids.hpp"
#include "engine/voxel/VoxelTypes.hpp"

#include <cmath>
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
glm::mat4 projectionMatrix(float aspect, float verticalFovDegrees = kVerticalFovDegrees);

struct MoveInput {
    bool forward = false;
    bool back = false;
    bool left = false;
    bool right = false;
    bool jump = false;
    bool sneak = false;   // Slow, and no falling off edges. Flying: down.
    bool sprint = false;  // The sprint key is held.
};

// Walking, jumping, sneaking, sprinting, swimming, being carried by a current and flying with the numbers of
// Minecraft's Java Edition. The simulation runs in ticks of 1/20 s, like the game
// itself, and the renderer interpolates between them; the view direction is the
// exception and follows the mouse on every frame.
//
// Units of the numbers below: blocks per tick, one tick being kTickSeconds.
class Player {
   public:
    using SolidQuery = std::function<bool(int x, int y, int z)>;
    // How high the water stands in a block, in blocks from its bottom: 0 if there is none, 1 if it is full.
    using WaterHeightQuery = std::function<double(int x, int y, int z)>;
    // Which way the water in a block runs, as a vector of length 1 (or 0 if it stands still).
    using WaterFlowQuery = std::function<Engine::Voxel::WaterFlow(int x, int y, int z)>;
    // How slippery the block at a position is: 0.6 for most, close to 1 for ice.
    using FrictionQuery = std::function<float(int x, int y, int z)>;

    // What the body touches. Only isSolid is needed; without the others there is no water and the ground
    // is ordinary.
    struct Surroundings {
        SolidQuery isSolid;
        WaterHeightQuery waterHeight;
        WaterFlowQuery waterFlow;
        FrictionQuery friction;
    };

    static constexpr float kTickSeconds = 1.0f / 20.0f;

    // Puts the player at eyePosition, on the ground and at rest.
    void spawn(const glm::dvec3& eyePosition, float yaw, float pitch);
    // Moves straight up until the body is clear of solid blocks, for a spawn
    // point that has since been built over.
    void unstick(const SolidQuery& isSolid);
    // Turns the view by a mouse movement in screen units.
    void look(double dx, double dy);
    // One game tick.
    void tick(const MoveInput& input, const Surroundings& around);
    // The same, with water that fills its blocks and does not flow. isWater is optional.
    void tick(const MoveInput& input, const SolidQuery& isSolid, const SolidQuery& isWater = {});

    // The eyes as of the last tick, looking where the mouse points now.
    const Pose& pose() const noexcept { return current; }
    // Between the last two ticks; t is the share of a tick that has passed since.
    Pose poseAt(float t) const;

    bool grounded() const noexcept { return onGround; }
    // The body is in water: it swims, is slowed and is pushed by the current.
    bool inWater() const noexcept { return swimming; }
    // The eyes are under the surface.
    bool eyesInWater() const noexcept { return eyesUnderwater; }
    // Sprinting under water: the body goes the way the view points, up and down too.
    bool swimSprinting() const noexcept { return swimSprint; }
    bool flying() const noexcept { return isFlying; }
    bool sneaking() const noexcept { return isSneaking; }
    bool sprinting() const noexcept { return isSprinting; }
    // How far the body moved in the last tick, in blocks per second.
    float horizontalSpeed() const { return static_cast<float>(std::hypot(moved.x, moved.z)) / kTickSeconds; }
    float verticalSpeed() const noexcept { return static_cast<float>(moved.y) / kTickSeconds; }
    // True if the body overlaps that block cell.
    bool occupies(Engine::Voxel::Int3 cell) const;

   private:
    // The body is 0.6 wide and 1.8 high, or 1.5 when sneaking, and stands at `feet`.
    double bodyHeight() const noexcept;
    bool collides(const glm::dvec3& feetPosition, double height, const SolidQuery& isSolid) const;
    bool collidesAt(const glm::dvec3& offset, const SolidQuery& isSolid) const;
    // How far the body can move along an axis (0 = x, 1 = y, 2 = z), at most `distance`.
    double clearDistance(int axis, double distance, const SolidQuery& isSolid) const;
    // Moves by `wanted` and reports which axes were blocked.
    void moveBody(glm::dvec3 wanted, const SolidQuery& isSolid, bool& blockedHorizontally, bool& blockedBelow);
    // Sneaking on an edge: shortens a move so that the body stays on the ground.
    glm::dvec3 keepOnEdge(glm::dvec3 wanted, const SolidQuery& isSolid) const;
    void accelerate(float speed, float strafe, float ahead);
    // How high the water reaches above the feet within the body, and the push of the current on it.
    struct WaterContact {
        double height = 0.0;  // Above the feet; 0 if the body is not in water.
        glm::dvec3 push{ 0.0 };
    };
    WaterContact touchWater(const Surroundings& around) const;
    void clampToWorld();
    void updateEyes();

    Pose current;
    glm::dvec3 feet{ 0.0 };
    glm::dvec3 velocity{ 0.0 };  // Blocks per tick.
    glm::dvec3 moved{ 0.0 };     // Distance covered in the last tick.
    glm::dvec3 previousEye{ 0.0 };
    double eyeHeight = 1.62;
    bool onGround = false;
    bool swimming = false;  // The body is in water.
    bool eyesUnderwater = false;
    bool swimSprint = false;
    double waterDepth = 0.0;  // How far up the body the water reaches, in blocks.
    bool isFlying = false;
    bool isSneaking = false;
    bool isSprinting = false;
    bool horizontalCollision = false;
    int jumpDelay = 0;    // Ticks until holding jump jumps again.
    int flyTapTimer = 0;  // Ticks left for the second tap of a double tap.
    Engine::Platform::KeyPress jumpPress;
};

}  // namespace Game
