#include "Stride.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Game {
namespace {
constexpr float kStrideLength = 2.1f;
constexpr float kWalkSpeed = 4.3f;
constexpr float kSprintSpeed = 5.6f;
constexpr float kSlowestStep = 0.6f;
constexpr float kSwaySeconds = 0.10f;
constexpr glm::vec2 kReach{ 0.040f, 0.055f };
constexpr float kJumpSpeed = 5.0f;
constexpr float kSoftLanding = 4.5f;
constexpr float kHardLanding = 22.0f;
constexpr float kRungHeight = 0.95f;
constexpr float kStrokeLength = 2.6f;
constexpr float kSplashPause = 0.40f;
}

void Stride::update(float seconds, const Motion& motion)
{
    happened.clear();
    const bool onFoot = motion.grounded && !motion.flying;
    const bool walking = onFoot && !motion.inWater;
    const float speed = onFoot ? motion.horizontalSpeed : 0.0f;
    const float pace = std::min(speed / kWalkSpeed, 1.3f);
    sway += ((walking ? std::min(pace, 1.2f) : 0.0f) - sway) * (1.0f - std::exp(-seconds / kSwaySeconds));

    const float stepsBefore = std::floor(phase);
    phase += speed * seconds / (kStrideLength * (0.55f + 0.45f * pace));
    if (std::floor(phase) != stepsBefore && speed > kSlowestStep)
        happened.push_back({ walking ? Movement::Step : Movement::Wade, std::clamp(speed / kSprintSpeed, 0.15f, 1.0f) });
    phase = std::fmod(phase, 2.0f);

    sinceSplash += seconds;
    if (started) {
        if (walking && !wasGrounded && fallSpeed > kSoftLanding)
            happened.push_back({ Movement::Land, std::clamp(fallSpeed / kHardLanding, 0.25f, 1.0f) });
        if (!motion.grounded && wasGrounded && !motion.flying && !motion.inWater && motion.verticalSpeed > kJumpSpeed)
            happened.push_back({ Movement::Jump, 0.45f });
        if (motion.inWater != wasInWater && !motion.flying && sinceSplash > kSplashPause) {
            const float strength = motion.inWater ? std::clamp(fallSpeed / 14.0f, 0.12f, 1.0f) : 0.12f;
            happened.push_back({ motion.inWater ? Movement::EnterWater : Movement::LeaveWater, strength });
            sinceSplash = 0.0f;
        }
    }
    fallSpeed = motion.grounded || motion.flying || motion.inWater ? 0.0f : std::max(fallSpeed, -motion.verticalSpeed);

    const float rise = std::abs(motion.verticalSpeed);
    climbed = motion.climbing && !motion.grounded ? climbed + rise * seconds : 0.5f * kRungHeight;
    if (climbed >= kRungHeight) {
        climbed -= kRungHeight;
        happened.push_back({ Movement::Climb, 0.45f });
    }

    const float swimSpeed = std::hypot(motion.horizontalSpeed, motion.verticalSpeed);
    const bool swimming = motion.inWater && !motion.grounded && !motion.flying;
    swum = swimming ? swum + swimSpeed * seconds : 0.6f * kStrokeLength;
    if (swum >= kStrokeLength) {
        swum -= kStrokeLength;
        if (swimSpeed > 0.8f)
            happened.push_back({ Movement::Swim, std::clamp(swimSpeed / kSprintSpeed, 0.25f, 1.0f) });
    }

    started = true;
    wasGrounded = motion.grounded;
    wasInWater = motion.inWater;
}

glm::vec2 Stride::viewOffset() const
{
    const float angle = std::numbers::pi_v<float> * phase;
    return sway * kReach * glm::vec2(std::sin(angle), -std::abs(std::cos(angle)));
}
}
