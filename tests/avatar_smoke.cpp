#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/AvatarAnimator.hpp"
#include "engine/render/AvatarModel.hpp"
#include "engine/voxel/Materials.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <iostream>
#include <numbers>

using namespace Engine::Render;
using Engine::Voxel::BlockTile;

namespace {
bool finite(const glm::vec3& v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

void run(AvatarAnimator& animator, const AvatarMotion& motion, float seconds)
{
    for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f)
        animator.update(1.0f / 60.0f, motion);
}

struct Bounds {
    glm::vec3 low{ 1.0e9f };
    glm::vec3 high{ -1.0e9f };
};

Bounds boundsOf(const AvatarBuild& build)
{
    Bounds bounds;
    for (const AvatarInstance& part : build.parts) {
        const glm::quat q(part.rotation.w, part.rotation.x, part.rotation.y, part.rotation.z);
        for (int corner = 0; corner < 8; ++corner) {
            const glm::vec3 point = part.size * glm::vec3(float(corner & 1), float((corner >> 1) & 1), float((corner >> 2) & 1));
            const glm::vec3 world = part.position + q * (point * part.scale);
            bounds.low = glm::min(bounds.low, world);
            bounds.high = glm::max(bounds.high, world);
        }
    }
    return bounds;
}

void standingBodyHasTheRightShape()
{
    AvatarPose pose;
    pose.heading = std::numbers::pi_v<float> * 0.5f;
    const AvatarBuild build = buildAvatar(pose, { 10.0f, 64.0f, -5.0f }, 1.0f, 0.0f);
    const Bounds bounds = boundsOf(build);
    assert(std::abs(bounds.low.y - 64.0f) < 1.0e-3f);
    assert(std::abs((bounds.high.y - bounds.low.y) - kAvatarHeight) < 0.01f);
    assert(std::abs((bounds.high.x - bounds.low.x) - 16.0f * kAvatarUnit) < 0.02f);
    assert(std::abs((bounds.low.x + bounds.high.x) * 0.5f - 10.0f) < 0.01f);
    for (const AvatarInstance& part : build.parts) {
        assert(std::abs(glm::length(part.rotation) - 1.0f) < 1.0e-4f);
        assert(finite(part.position) && part.scale > 0.0f);
        assert(part.size.x >= 3.0f && part.size.y >= 2.0f && part.size.z >= 3.0f);
        for (int face = 0; face < 6; ++face) {
            const std::uint32_t pack = face < 4 ? part.tilesLow : part.tilesHigh;
            const std::uint32_t tile = (pack >> (8 * (face & 3))) & 255u;
            assert(tile >= Engine::Voxel::kFirstAvatarTile && tile < Engine::Voxel::kBlockTileCount);
        }
    }
    assert(build.parts[static_cast<std::size_t>(AvatarPart::Head)].tilesHigh >> 8 == static_cast<std::uint32_t>(BlockTile::AvatarFace));
}

void everyPartHasAParentBeforeIt()
{
    for (std::size_t i = 1; i < kAvatarPartCount; ++i)
        assert(static_cast<std::size_t>(avatarParent(static_cast<AvatarPart>(i))) < i);
    assert(avatarParent(AvatarPart::Pelvis) == AvatarPart::Pelvis);
}

void headingTurnsTheBody()
{
    AvatarPose pose;
    pose.heading = 0.0f;
    const AvatarBuild facingEast = buildAvatar(pose, { 0.0f, 0.0f, 0.0f }, 1.0f, 0.0f);
    const AvatarInstance& head = facingEast.parts[static_cast<std::size_t>(AvatarPart::Head)];
    const glm::quat q(head.rotation.w, head.rotation.x, head.rotation.y, head.rotation.z);
    const glm::vec3 forward = q * glm::vec3(0.0f, 0.0f, 1.0f);
    assert(forward.x > 0.99f && std::abs(forward.z) < 1.0e-3f);

    pose.heading = std::numbers::pi_v<float> * 0.5f;
    const AvatarBuild facingSouth = buildAvatar(pose, { 0.0f, 0.0f, 0.0f }, 1.0f, 0.0f);
    const AvatarInstance& turned = facingSouth.parts[static_cast<std::size_t>(AvatarPart::Head)];
    const glm::quat r(turned.rotation.w, turned.rotation.x, turned.rotation.y, turned.rotation.z);
    const glm::vec3 turnedForward = r * glm::vec3(0.0f, 0.0f, 1.0f);
    assert(turnedForward.z > 0.99f && std::abs(turnedForward.x) < 1.0e-3f);
}

void idleStandsStill()
{
    AvatarAnimator animator;
    animator.reset(0.3f);
    run(animator, { .viewYaw = 0.3f }, 2.0f);
    const AvatarPose& pose = animator.pose();
    assert(std::abs(pose[AvatarPart::LeftThigh].x) < 0.02f && std::abs(pose[AvatarPart::RightThigh].x) < 0.02f);
    assert(std::abs(pose[AvatarPart::LeftShin].x) < 0.02f);
    assert(animator.planarSpeed() < 0.01f && animator.crouchAmount() < 0.01f);
    assert(pose.groundLock > 0.99f);
}

void walkingSwingsOppositeLimbs()
{
    AvatarAnimator animator;
    animator.reset(0.0f);
    float rightMin = 1.0e9f, rightMax = -1.0e9f;
    bool opposite = true;
    bool armsOpposeLegs = true;
    const AvatarMotion walk{ .velocity = { 4.3f, 0.0f, 0.0f }, .viewYaw = 0.0f };
    run(animator, walk, 1.0f);
    for (int i = 0; i < 240; ++i) {
        animator.update(1.0f / 60.0f, walk);
        const AvatarPose& pose = animator.pose();
        const float right = pose[AvatarPart::RightThigh].x;
        const float left = pose[AvatarPart::LeftThigh].x;
        rightMin = std::min(rightMin, right);
        rightMax = std::max(rightMax, right);
        opposite = opposite && std::abs(right + left) < 0.55f * std::max(std::abs(right), std::abs(left)) + 0.35f;
        armsOpposeLegs = armsOpposeLegs && pose[AvatarPart::LeftUpperArm].x * pose[AvatarPart::LeftThigh].x <= 1.0e-4f;
        assert(pose[AvatarPart::RightShin].x >= -1.0e-4f && pose[AvatarPart::LeftShin].x >= -1.0e-4f);
    }
    assert(rightMax - rightMin > 1.0f);
    assert(opposite);
    assert(armsOpposeLegs);
    assert(animator.planarSpeed() > 4.0f);
}

void sprintingLeansForward()
{
    AvatarAnimator animator;
    animator.reset(0.0f);
    run(animator, { .velocity = { 5.6f, 0.0f, 0.0f }, .viewYaw = 0.0f }, 1.5f);
    assert(animator.pose()[AvatarPart::Torso].x > 0.15f);
    assert(animator.pose()[AvatarPart::LeftForearm].x < -0.5f || animator.pose()[AvatarPart::RightForearm].x < -0.5f);
}

void sneakingCrouches()
{
    AvatarAnimator animator;
    animator.reset(0.0f);
    run(animator, { .sneaking = true }, 1.0f);
    const AvatarPose& pose = animator.pose();
    assert(animator.crouchAmount() > 0.95f);
    assert(pose[AvatarPart::Torso].x > 0.4f);
    assert(pose[AvatarPart::LeftShin].x > 1.0f);
    const AvatarBuild crouched = buildAvatar(pose, { 0.0f, 0.0f, 0.0f }, 1.0f, 0.0f);
    assert(boundsOf(crouched).high.y < 1.7f);
    assert(std::abs(boundsOf(crouched).low.y) < 1.0e-3f);
}

void jumpingRaisesTheArms()
{
    AvatarAnimator animator;
    animator.reset(0.0f);
    run(animator, { .velocity = { 0.0f, 8.0f, 0.0f }, .grounded = false }, 0.6f);
    assert(animator.airAmount() > 0.9f);
    assert(animator.pose().groundLock < 0.05f);
    assert(animator.pose()[AvatarPart::LeftUpperArm].x < -0.6f);
    run(animator, { .velocity = { 0.0f, -12.0f, 0.0f }, .grounded = false }, 0.8f);
    assert(animator.pose()[AvatarPart::LeftUpperArm].z > 0.8f && animator.pose()[AvatarPart::RightUpperArm].z < -0.8f);
}

void flyingLeansIntoTheMovement()
{
    AvatarAnimator animator;
    animator.reset(0.0f);
    run(animator, { .velocity = { 10.0f, 0.0f, 0.0f }, .grounded = false, .flying = true }, 2.0f);
    assert(animator.flyAmount() > 0.95f);
    assert(animator.pose()[AvatarPart::Pelvis].x > 0.6f);
    assert(animator.pose().groundLock < 0.05f);
}

void swimmingCrawls()
{
    AvatarAnimator animator;
    animator.reset(0.0f);
    run(animator, { .velocity = { 3.0f, 0.0f, 0.0f }, .grounded = false, .swimming = true, .swimSprinting = true }, 2.5f);
    assert(animator.swimAmount() > 0.9f);
    assert(animator.pose()[AvatarPart::Pelvis].x > 0.9f);
}

void swimmingArmsStayInStepAndNeverSpin()
{
    AvatarAnimator animator;
    animator.reset(0.0f);
    constexpr float dt = 1.0f / 60.0f;
    float previousLeft = -1.0e9f;
    float previousRight = 0.0f;
    float maxStep = 0.0f;
    float largest = 0.0f;
    auto swim = [&](float seconds, float speed, bool sprint, bool backward) {
        for (float t = 0.0f; t < seconds; t += dt) {
            AvatarMotion motion;
            motion.viewYaw = 0.0f;
            motion.grounded = false;
            motion.swimming = true;
            motion.swimSprinting = sprint;
            motion.velocity = { backward ? -speed : speed, 0.0f, 0.0f };
            animator.update(dt, motion);
            const float left = animator.pose()[AvatarPart::LeftUpperArm].x;
            const float right = animator.pose()[AvatarPart::RightUpperArm].x;
            if (previousLeft > -1.0e8f)
                maxStep = std::max({ maxStep, std::abs(std::remainder(left - previousLeft, 2.0f * std::numbers::pi_v<float>)),
                                     std::abs(std::remainder(right - previousRight, 2.0f * std::numbers::pi_v<float>)) });
            largest = std::max({ largest, std::abs(left), std::abs(right) });
            previousLeft = left;
            previousRight = right;
        }
    };
    swim(2.0f, 2.0f, false, false);
    swim(5.0f, 4.0f, true, false);
    swim(4.0f, 4.0f, true, true);
    swim(2.0f, 2.0f, false, false);
    swim(3.0f, 4.0f, true, false);
    swim(2.0f, 0.0f, false, false);
    assert(largest < 1.35f * std::numbers::pi_v<float>);
    assert(maxStep < 0.45f);

    AvatarAnimator forward;
    forward.reset(0.0f);
    AvatarMotion crawl;
    crawl.grounded = false;
    crawl.swimming = true;
    crawl.swimSprinting = true;
    crawl.velocity = { 4.0f, 0.0f, 0.0f };
    run(forward, crawl, 1.0f);
    float first = forward.pose()[AvatarPart::LeftUpperArm].x;
    run(forward, crawl, 0.1f);
    float second = forward.pose()[AvatarPart::LeftUpperArm].x;
    assert(std::remainder(second - first, 2.0f * std::numbers::pi_v<float>) > 0.0f);

    AvatarAnimator backward;
    backward.reset(0.0f);
    crawl.velocity = { -4.0f, 0.0f, 0.0f };
    run(backward, crawl, 2.0f);
    assert(std::abs(backward.pose()[AvatarPart::Pelvis].x) < 0.6f);
}

void lookingTurnsTheHeadThenTheBody()
{
    AvatarAnimator animator;
    animator.reset(0.0f);
    run(animator, { .viewYaw = 0.5f, .viewPitch = 0.4f }, 0.5f);
    assert(std::abs(animator.bodyYaw()) < 1.0e-3f);
    assert(animator.pose()[AvatarPart::Head].y < -0.2f);
    assert(animator.pose()[AvatarPart::Head].x < -0.3f);

    run(animator, { .viewYaw = 2.0f }, 2.0f);
    assert(std::abs(animator.bodyYaw() - 2.0f) < AvatarAnimator::kHeadLimit + 0.05f);
    assert(animator.bodyYaw() > 0.9f);

    run(animator, { .velocity = { 0.0f, 0.0f, 4.3f }, .viewYaw = 2.0f }, 1.0f);
    assert(std::abs(animator.bodyYaw() - 2.0f) < 0.05f);
}

void swingingMovesOnlyTheRightArm()
{
    AvatarAnimator animator;
    animator.reset(0.0f);
    run(animator, {}, 0.5f);
    const float rest = animator.pose()[AvatarPart::RightUpperArm].x;
    animator.swing();
    float lowest = rest;
    for (int i = 0; i < 12; ++i) {
        animator.update(1.0f / 60.0f, {});
        lowest = std::min(lowest, animator.pose()[AvatarPart::RightUpperArm].x);
    }
    assert(lowest < rest - 1.0f);
    assert(std::abs(animator.pose()[AvatarPart::LeftUpperArm].x) < 0.05f);
    run(animator, {}, 0.5f);
    assert(std::abs(animator.pose()[AvatarPart::RightUpperArm].x - rest) < 0.05f);
    assert(animator.swingProgress() == 0.0f);
}

void randomMotionNeverProducesBadNumbers()
{
    AvatarAnimator animator;
    animator.reset(0.0f);
    std::uint32_t seed = 12345;
    const auto next = [&seed] {
        seed = seed * 1664525u + 1013904223u;
        return float(seed >> 8) / float(1u << 24);
    };
    for (int i = 0; i < 4000; ++i) {
        AvatarMotion motion{ .velocity = { (next() - 0.5f) * 20.0f, (next() - 0.5f) * 30.0f, (next() - 0.5f) * 20.0f },
                             .viewYaw = (next() - 0.5f) * 40.0f,
                             .viewPitch = (next() - 0.5f) * 3.0f,
                             .grounded = next() > 0.5f,
                             .sneaking = next() > 0.8f,
                             .flying = next() > 0.9f,
                             .swimming = next() > 0.85f,
                             .swimSprinting = next() > 0.5f };
        if (next() > 0.95f)
            animator.swing();
        animator.update(next() * 0.05f, motion);
        for (const glm::vec3& angles : animator.pose().angles)
            assert(finite(angles));
        const AvatarBuild build = buildAvatar(animator.pose(), { 0.0f, 70.0f, 0.0f }, 1.0f, 0.0f);
        for (const AvatarInstance& part : build.parts)
            assert(finite(part.position) && std::abs(glm::length(part.rotation) - 1.0f) < 1.0e-3f);
    }
}
}

int main()
{
    standingBodyHasTheRightShape();
    everyPartHasAParentBeforeIt();
    headingTurnsTheBody();
    idleStandsStill();
    walkingSwingsOppositeLimbs();
    sprintingLeansForward();
    sneakingCrouches();
    jumpingRaisesTheArms();
    flyingLeansIntoTheMovement();
    swimmingCrawls();
    swimmingArmsStayInStepAndNeverSpin();
    lookingTurnsTheHeadThenTheBody();
    swingingMovesOnlyTheRightArm();
    randomMotionNeverProducesBadNumbers();
    std::cout << "Avatar model and animation checks passed.\n";
}
