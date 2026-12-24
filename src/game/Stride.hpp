#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace Game {
struct Motion {
    float horizontalSpeed = 0.0f;
    float verticalSpeed = 0.0f;
    bool grounded = false;
    bool flying = false;
    bool inWater = false;
    bool climbing = false;
};

enum class Movement : std::uint8_t { Step, Jump, Land, Climb, Wade, Swim, EnterWater, LeaveWater };

struct MovementEvent {
    Movement kind = Movement::Step;
    float strength = 1.0f;
};

class Stride {
   public:
    void update(float seconds, const Motion& motion);

    const std::vector<MovementEvent>& events() const noexcept { return happened; }
    glm::vec2 viewOffset() const;

   private:
    float phase = 0.0f;
    float sway = 0.0f;
    float climbed = 0.0f;
    float swum = 0.0f;
    float fallSpeed = 0.0f;
    float sinceSplash = 1.0f;
    bool started = false;
    bool wasGrounded = false;
    bool wasInWater = false;
    std::vector<MovementEvent> happened;
};
}
