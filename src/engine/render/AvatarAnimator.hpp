#pragma once

#include "AvatarModel.hpp"

#include <array>
#include <glm/glm.hpp>

namespace Engine::Render {
struct AvatarMotion {
    glm::vec3 velocity{ 0.0f };
    float viewYaw = 0.0f;
    float viewPitch = 0.0f;
    bool grounded = true;
    bool sneaking = false;
    bool flying = false;
    bool swimming = false;
    bool swimSprinting = false;
    float guard = 0.0f;
};

class AvatarAnimator {
   public:
    static constexpr float kSwingSeconds = 0.28f;
    static constexpr float kHeadLimit = 0.95f;

    void reset(float yaw);
    void swing(float seconds = kSwingSeconds);
    void update(float seconds, const AvatarMotion& motion);

    const AvatarPose& pose() const noexcept { return current; }
    float bodyYaw() const noexcept { return heading; }
    float planarSpeed() const noexcept { return speed; }
    float crouchAmount() const noexcept { return crouch; }
    float airAmount() const noexcept { return air; }
    float flyAmount() const noexcept { return fly; }
    float swimAmount() const noexcept { return swim; }
    float swingProgress() const noexcept { return swingTime < 0.0f ? 0.0f : swingTime / swingLength; }

   private:
    using Angles = std::array<glm::vec3, kAvatarPartCount>;

    Angles groundAngles(float stride, float run, float direction, float idle) const;
    Angles airAngles(float fall) const;
    Angles flyAngles(float tilt) const;
    Angles swimAngles() const;

    AvatarPose current;
    float heading = 0.0f;
    float time = 0.0f;
    float phase = 0.0f;
    float swimPhase = 0.0f;
    float crawlPhase = 0.0f;
    std::array<float, 2> armAngle{ -0.5f, -0.5f };
    float speed = 0.0f;
    float forwardSpeed = 0.0f;
    float vertical = 0.0f;
    float direction = 1.0f;
    float crouch = 0.0f;
    float air = 0.0f;
    float fly = 0.0f;
    float swim = 0.0f;
    float crawl = 0.0f;
    float ground = 1.0f;
    float swingTime = -1.0f;
    float swingLength = kSwingSeconds;
    float guard = 0.0f;
};
}
