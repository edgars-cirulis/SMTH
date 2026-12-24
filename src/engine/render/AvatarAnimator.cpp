#include "AvatarAnimator.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Engine::Render {
namespace {
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kTwoPi = 2.0f * kPi;

float wrapAngle(float angle)
{
    return std::remainder(angle, kTwoPi);
}

float approach(float value, float target, float rate, float seconds)
{
    return value + (target - value) * (1.0f - std::exp(-rate * seconds));
}

float smoothRange(float low, float high, float x)
{
    const float t = std::clamp((x - low) / (high - low), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

constexpr std::size_t index(AvatarPart part)
{
    return static_cast<std::size_t>(part);
}
}

void AvatarAnimator::reset(float yaw)
{
    *this = AvatarAnimator{};
    heading = yaw;
    current.heading = yaw;
}

void AvatarAnimator::swing(float seconds)
{
    if (swingTime >= 0.0f && swingTime <= 0.55f * swingLength)
        return;
    swingTime = 0.0f;
    swingLength = seconds;
}

AvatarAnimator::Angles AvatarAnimator::groundAngles(float stride, float run, float walkDirection, float idle) const
{
    Angles a{};
    const auto at = [&a](AvatarPart part) -> glm::vec3& { return a[index(part)]; };

    const float swingAmplitude = 0.62f * stride;
    const float kneeAmplitude = std::lerp(0.85f, 1.55f, run) * std::min(stride, 1.0f);
    const auto leg = [&](float theta, AvatarPart thigh, AvatarPart shin, AvatarPart foot) {
        const float forward = walkDirection * swingAmplitude * std::sin(theta) + crouch * 0.70f;
        const float flex = kneeAmplitude * std::max(0.0f, walkDirection * std::cos(theta)) + crouch * 1.20f;
        at(thigh).x = -forward;
        at(shin).x = flex;
        const float flatten = forward >= 0.0f ? 0.9f : 0.45f;
        at(foot).x = -(at(thigh).x + at(shin).x) * flatten;
    };
    leg(phase, AvatarPart::RightThigh, AvatarPart::RightShin, AvatarPart::RightFoot);
    leg(phase + kPi, AvatarPart::LeftThigh, AvatarPart::LeftShin, AvatarPart::LeftFoot);

    const float armAmplitude = (0.45f + 0.35f * run) * stride;
    const float armSwing = walkDirection * armAmplitude * std::sin(phase);
    const float sway = 0.03f * idle;
    at(AvatarPart::LeftUpperArm) = { -armSwing - 0.1f * crouch, 0.0f, 0.05f + sway * std::sin(time * 1.7f) };
    at(AvatarPart::RightUpperArm) = { armSwing - 0.1f * crouch, 0.0f, -0.05f - sway * std::sin(time * 1.7f + 1.3f) };
    const float elbowBase = 0.10f + 0.95f * run * std::min(stride, 1.0f) + 0.25f * crouch;
    const float elbowLeft = elbowBase + 0.25f * std::max(0.0f, armSwing) * stride;
    const float elbowRight = elbowBase + 0.25f * std::max(0.0f, -armSwing) * stride;
    at(AvatarPart::LeftForearm).x = -elbowLeft;
    at(AvatarPart::RightForearm).x = -elbowRight;
    at(AvatarPart::LeftHand).x = -0.12f;
    at(AvatarPart::RightHand).x = -0.12f;

    const float twist = (0.18f + 0.10f * run) * std::min(stride, 1.4f) * walkDirection * std::sin(phase);
    at(AvatarPart::Pelvis) = { 0.10f * crouch + 0.04f * run, 0.6f * twist, 0.025f * idle * std::sin(time * 0.45f) };
    at(AvatarPart::Torso) = { 0.03f + 0.20f * run + 0.50f * crouch + 0.012f * idle * std::sin(time * 1.9f), -twist,
                              -0.02f * idle * std::sin(time * 0.45f) };
    return a;
}

AvatarAnimator::Angles AvatarAnimator::airAngles(float fall) const
{
    Angles a{};
    const auto at = [&a](AvatarPart part) -> glm::vec3& { return a[index(part)]; };

    at(AvatarPart::LeftUpperArm) = { std::lerp(-0.9f, -0.15f, fall), 0.0f, std::lerp(0.35f, 1.05f, fall) };
    at(AvatarPart::RightUpperArm) = { std::lerp(-0.9f, -0.15f, fall), 0.0f, -std::lerp(0.35f, 1.05f, fall) };
    at(AvatarPart::LeftForearm).x = -std::lerp(0.5f, 0.2f, fall);
    at(AvatarPart::RightForearm).x = -std::lerp(0.5f, 0.2f, fall);

    at(AvatarPart::RightThigh) = { -std::lerp(0.55f, 0.20f, fall), 0.0f, -0.05f - 0.10f * fall };
    at(AvatarPart::RightShin).x = std::lerp(1.0f, 0.35f, fall);
    at(AvatarPart::LeftThigh) = { std::lerp(0.25f, 0.10f, fall), 0.0f, 0.05f + 0.10f * fall };
    at(AvatarPart::LeftShin).x = std::lerp(0.6f, 0.25f, fall);
    at(AvatarPart::RightFoot).x = -(at(AvatarPart::RightThigh).x + at(AvatarPart::RightShin).x) * 0.5f;
    at(AvatarPart::LeftFoot).x = -(at(AvatarPart::LeftThigh).x + at(AvatarPart::LeftShin).x) * 0.5f;
    at(AvatarPart::Torso).x = 0.05f * (1.0f - fall);
    return a;
}

AvatarAnimator::Angles AvatarAnimator::flyAngles(float tilt) const
{
    Angles a{};
    const auto at = [&a](AvatarPart part) -> glm::vec3& { return a[index(part)]; };

    const float bob = std::sin(time * 1.8f);
    const float roll = (0.30f + 0.12f * bob) * (1.0f - tilt) + 0.25f * tilt;
    at(AvatarPart::LeftUpperArm) = { 0.10f * (1.0f - tilt) + 0.45f * tilt, 0.0f, roll };
    at(AvatarPart::RightUpperArm) = { 0.10f * (1.0f - tilt) + 0.45f * tilt, 0.0f, -roll };
    at(AvatarPart::LeftForearm).x = -0.15f;
    at(AvatarPart::RightForearm).x = -0.15f;

    const float legBob = 0.06f * std::sin(time * 1.4f);
    const float trail = 0.35f * tilt;
    at(AvatarPart::LeftThigh) = { -0.10f * (1.0f - tilt) + trail + legBob, 0.0f, 0.05f };
    at(AvatarPart::RightThigh) = { -0.10f * (1.0f - tilt) + trail - legBob, 0.0f, -0.05f };
    at(AvatarPart::LeftShin).x = 0.20f + 0.15f * tilt;
    at(AvatarPart::RightShin).x = 0.20f + 0.15f * tilt;
    at(AvatarPart::LeftFoot).x = -(at(AvatarPart::LeftThigh).x + at(AvatarPart::LeftShin).x) * 0.4f;
    at(AvatarPart::RightFoot).x = -(at(AvatarPart::RightThigh).x + at(AvatarPart::RightShin).x) * 0.4f;

    at(AvatarPart::Pelvis).x = 0.85f * tilt;
    at(AvatarPart::Torso).x = 0.04f * bob;
    return a;
}

AvatarAnimator::Angles AvatarAnimator::swimAngles() const
{
    Angles tread{};
    Angles crawlPose{};
    const auto treading = [&tread](AvatarPart part) -> glm::vec3& { return tread[index(part)]; };
    const auto crawling = [&crawlPose](AvatarPart part) -> glm::vec3& { return crawlPose[index(part)]; };

    const float sculling = std::sin(swimPhase);
    treading(AvatarPart::LeftUpperArm) = { -0.5f - 0.3f * std::cos(swimPhase), 0.0f, 0.55f + 0.25f * sculling };
    treading(AvatarPart::RightUpperArm) = { -0.5f + 0.3f * std::cos(swimPhase), 0.0f, -0.55f + 0.25f * sculling };
    treading(AvatarPart::LeftForearm).x = -0.5f;
    treading(AvatarPart::RightForearm).x = -0.5f;
    for (int side = 0; side < 2; ++side) {
        const float theta = swimPhase + float(side) * kPi;
        const AvatarPart thigh = side == 0 ? AvatarPart::RightThigh : AvatarPart::LeftThigh;
        const AvatarPart shin = side == 0 ? AvatarPart::RightShin : AvatarPart::LeftShin;
        const AvatarPart foot = side == 0 ? AvatarPart::RightFoot : AvatarPart::LeftFoot;
        treading(thigh).x = -0.45f * std::sin(theta);
        treading(shin).x = 0.7f * std::max(0.0f, std::cos(theta));
        treading(foot).x = -0.4f * (treading(thigh).x + treading(shin).x);
    }
    treading(AvatarPart::Torso).x = 0.08f;

    crawling(AvatarPart::Pelvis).x = 1.25f;
    crawling(AvatarPart::Torso).x = 0.08f;
    crawling(AvatarPart::LeftUpperArm).z = 0.10f;
    crawling(AvatarPart::RightUpperArm).z = -0.10f;
    crawling(AvatarPart::LeftForearm).x = -0.35f - 0.35f * std::max(0.0f, std::sin(crawlPhase));
    crawling(AvatarPart::RightForearm).x = -0.35f - 0.35f * std::max(0.0f, -std::sin(crawlPhase));
    for (int side = 0; side < 2; ++side) {
        const float theta = 3.0f * crawlPhase + float(side) * kPi;
        const AvatarPart thigh = side == 0 ? AvatarPart::RightThigh : AvatarPart::LeftThigh;
        const AvatarPart shin = side == 0 ? AvatarPart::RightShin : AvatarPart::LeftShin;
        const AvatarPart foot = side == 0 ? AvatarPart::RightFoot : AvatarPart::LeftFoot;
        crawling(thigh).x = 0.22f * std::sin(theta);
        crawling(shin).x = 0.25f + 0.2f * std::sin(theta + 1.0f);
        crawling(foot).x = 0.25f;
    }

    Angles result{};
    for (std::size_t i = 0; i < result.size(); ++i)
        result[i] = glm::mix(tread[i], crawlPose[i], crawl);
    result[index(AvatarPart::LeftUpperArm)].x = armAngle[0];
    result[index(AvatarPart::RightUpperArm)].x = armAngle[1];
    return result;
}

void AvatarAnimator::update(float seconds, const AvatarMotion& motion)
{
    const float dt = std::clamp(seconds, 0.0f, 0.1f);
    time += dt;

    const glm::vec2 planar{ motion.velocity.x, motion.velocity.z };
    const float measured = glm::length(planar);
    speed = approach(speed, measured, 14.0f, dt);
    vertical = approach(vertical, motion.velocity.y, 12.0f, dt);

    const float relative = wrapAngle(motion.viewYaw - heading);
    const bool turning = speed > 0.25f || (motion.swimming && !motion.grounded && motion.swimSprinting);
    if (turning) {
        heading += relative * (1.0f - std::exp(-12.0f * dt));
    } else if (std::abs(relative) > kHeadLimit) {
        const float excess = relative - std::copysign(kHeadLimit, relative);
        heading += excess * (1.0f - std::exp(-10.0f * dt));
    }
    heading = wrapAngle(heading);
    const float lookYaw = std::clamp(wrapAngle(motion.viewYaw - heading), -1.5f, 1.5f);

    const glm::vec2 facing{ std::cos(heading), std::sin(heading) };
    forwardSpeed = glm::dot(planar, facing);
    const float wantedDirection = forwardSpeed >= -0.3f * measured ? 1.0f : -1.0f;
    direction = approach(direction, wantedDirection, 12.0f, dt);

    const bool swimming = motion.swimming && !motion.grounded && !motion.flying;
    const bool airborne = !motion.grounded && !motion.flying && !motion.swimming;
    crouch = approach(crouch, motion.sneaking && motion.grounded && !motion.flying ? 1.0f : 0.0f, 12.0f, dt);
    air = approach(air, airborne ? 1.0f : 0.0f, 10.0f, dt);
    fly = approach(fly, motion.flying ? 1.0f : 0.0f, 6.0f, dt);
    swim = approach(swim, swimming ? 1.0f : 0.0f, 6.0f, dt);
    const bool crawling = swimming && motion.swimSprinting && direction > 0.0f && swim > 0.9f;
    if (crawling && crawl < 0.03f)
        crawlPhase = wrapAngle(armAngle[0]);
    crawl = approach(crawl, crawling ? 1.0f : 0.0f, 10.0f, dt);
    ground = approach(ground, motion.grounded && !motion.flying && !swimming ? 1.0f : 0.0f, 14.0f, dt);

    const float run = smoothRange(4.8f, 5.6f, speed) * (1.0f - air) * (1.0f - fly);
    const float cycleLength = 2.0f + 0.1f * speed;
    phase = std::fmod(phase + kTwoPi * speed * dt / cycleLength, kTwoPi * 8.0f);
    swimPhase = std::fmod(swimPhase + dt * (1.9f + 0.3f * speed), kTwoPi);
    const float strokeRate = crawling ? 3.2f + 0.4f * speed : 0.0f;
    crawlPhase = wrapAngle(crawlPhase + dt * strokeRate);
    const float treadSwing = 0.3f * std::cos(swimPhase);
    const std::array<float, 2> armTarget =
        crawling ? std::array<float, 2>{ crawlPhase, crawlPhase + kPi } : std::array<float, 2>{ -0.5f - treadSwing, -0.5f + treadSwing };
    for (std::size_t i = 0; i < armAngle.size(); ++i) {
        const float error = wrapAngle(armTarget[i] - armAngle[i]);
        armAngle[i] += strokeRate * dt + error * (1.0f - std::exp(-7.0f * dt));
        if (swim > 0.995f || swim < 0.005f || std::abs(armAngle[i]) > 3.0f * kTwoPi)
            armAngle[i] = wrapAngle(armAngle[i]);
    }

    const float stride = std::clamp(speed / 4.3f, 0.0f, 1.45f) * smoothRange(0.05f, 0.9f, speed) * (motion.sneaking ? 0.7f : 1.0f);
    const float idle = 1.0f - smoothRange(0.05f, 0.9f, speed);
    const float fall = smoothRange(0.0f, 8.0f, -vertical);
    const float tilt = std::clamp(speed / 9.0f, 0.0f, 1.0f);

    const Angles onGround = groundAngles(stride, run, direction, idle);
    const Angles inAir = airAngles(fall);
    const Angles flying = flyAngles(tilt);
    const Angles swimmingPose = swimAngles();

    const float wAir = air;
    const float wFly = fly;
    const float wSwim = swim;
    const float wGround = std::max(0.0f, 1.0f - wAir - wFly - wSwim);
    const float total = wGround + wAir + wFly + wSwim;

    AvatarPose pose;
    pose.heading = heading;
    for (std::size_t i = 0; i < kAvatarPartCount; ++i)
        pose.angles[i] = (onGround[i] * wGround + inAir[i] * wAir + flying[i] * wFly + swimmingPose[i] * wSwim) / total;

    const float lean = pose[AvatarPart::Pelvis].x + pose[AvatarPart::Torso].x;
    pose[AvatarPart::Torso].y += -lookYaw * 0.22f;
    pose[AvatarPart::Head] = { std::clamp(-motion.viewPitch - 0.75f * lean, -1.4f, 1.4f), -lookYaw * 0.70f,
                               0.03f * idle * std::sin(time * 0.8f) };

    guard += (motion.guard - guard) * (1.0f - std::exp(-16.0f * dt));
    if (guard > 0.01f) {
        const auto raise = [&](AvatarPart part, const glm::vec3& wanted) { pose[part] = glm::mix(pose[part], wanted, guard); };
        raise(AvatarPart::LeftUpperArm, { -0.95f, 0.35f, 0.10f });
        raise(AvatarPart::LeftForearm, { -1.25f, 0.0f, 0.0f });
        raise(AvatarPart::RightUpperArm, { -0.55f, -0.10f, -0.12f });
        raise(AvatarPart::RightForearm, { -1.10f, 0.0f, 0.0f });
    }

    if (swingTime >= 0.0f) {
        swingTime += dt;
        const float t = std::min(swingTime / swingLength, 1.0f);
        const float stroke = std::sin(kPi * std::pow(t, 0.8f));
        pose[AvatarPart::RightUpperArm].x += -1.45f * stroke;
        pose[AvatarPart::RightUpperArm].z += -0.12f * stroke;
        pose[AvatarPart::RightForearm].x += -0.40f * stroke;
        pose[AvatarPart::Torso].y += 0.30f * stroke;
        pose[AvatarPart::Head].y -= 0.12f * stroke;
        if (swingTime >= swingLength)
            swingTime = -1.0f;
    }

    pose.offset = { 0.0f, 0.0f, -0.12f * crouch };
    pose.groundLock = ground;
    current = pose;
}
}
