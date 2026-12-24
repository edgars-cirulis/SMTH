#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/ShadowSchedule.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
#include <random>

using namespace Engine::Render;

namespace {
constexpr std::uint32_t kResolution = 1024;
constexpr float kGuardTexels = 1.75f;

CameraView makeCamera(const glm::vec3& position, float yaw, float pitch)
{
    CameraView camera;
    camera.position = position;
    camera.forward = glm::normalize(glm::vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)));
    camera.right = glm::normalize(glm::cross(camera.forward, glm::vec3(0.0f, 1.0f, 0.0f)));
    camera.up = glm::cross(camera.right, camera.forward);
    camera.fovRadians = glm::radians(70.0f);
    camera.aspect = 16.0f / 9.0f;
    return camera;
}

void assertCoversSlices(const CameraView& camera, const ShadowSchedule::Plan& plan, std::mt19937& random, const char* what, int frame)
{
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    const float tanHalf = std::tan(camera.fovRadians * 0.5f);
    float previous = camera.nearPlane;
    for (std::uint32_t cascade = 0; cascade < kShadowCascadeCount; ++cascade) {
        const float split = plan.cascades.splits[static_cast<int>(cascade)];
        const float guard = 2.0f * kGuardTexels / float(kResolution);
        for (int i = 0; i < 64; ++i) {
            const float depth = previous + (split - previous) * (0.5f + 0.5f * unit(random));
            const glm::vec3 point = camera.position + camera.forward * depth +
                                    camera.right * (unit(random) * tanHalf * camera.aspect * depth) +
                                    camera.up * (unit(random) * tanHalf * depth);
            const glm::vec4 clip = plan.cascades.viewProj[cascade] * glm::vec4(point, 1.0f);
            if (std::abs(clip.x) > 1.0f - guard || std::abs(clip.y) > 1.0f - guard || clip.z < 0.0f || clip.z > 1.0f) {
                std::cerr << what << ": frame " << frame << ", cascade " << cascade << " does not cover a point at depth " << depth
                          << " (clip " << clip.x << ", " << clip.y << ", " << clip.z << ")\n";
                assert(false);
            }
        }
        previous = split;
    }
}
}

int main()
{
    const glm::vec3 towardsSun = glm::normalize(glm::vec3(0.35f, 0.85f, 0.15f));
    std::mt19937 random(7);

    {
        ShadowSchedule schedule;
        const CameraView camera = makeCamera({ 3.0f, 70.0f, 5.0f }, 0.3f, -0.2f);
        const ShadowCascades fitted = fitShadowCascades(camera, towardsSun, {}, kResolution);
        std::array<unsigned, kShadowCascadeCount> drawn{};
        constexpr int kFrames = 64;
        for (int frame = 0; frame < kFrames; ++frame) {
            const ShadowSchedule::Plan plan = schedule.plan(fitted, towardsSun, true);
            if (frame == 0)
                assert(plan.redraw == 0xF);
            for (std::uint32_t cascade = 0; cascade < kShadowCascadeCount; ++cascade)
                drawn[cascade] += (plan.redraw >> cascade) & 1u;
            assertCoversSlices(camera, plan, random, "still", frame);
        }
        assert(drawn[0] == kFrames && drawn[1] == kFrames);
        assert(drawn[2] <= kFrames / 2 + 1 && drawn[2] >= kFrames / 2);
        assert(drawn[3] <= kFrames / 4 + 1 && drawn[3] >= kFrames / 4);
        std::cout << "Still camera over " << kFrames << " frames: cascades drawn " << drawn[0] << ' ' << drawn[1] << ' ' << drawn[2] << ' '
                  << drawn[3] << '\n';

        ShadowSchedule other;
        other.plan(fitted, towardsSun, true);
        unsigned together = 0;
        for (int frame = 1; frame < kFrames; ++frame) {
            const std::uint32_t redraw = other.plan(fitted, towardsSun, true).redraw;
            together += ((redraw >> 2) & (redraw >> 3)) & 1u;
        }
        assert(together == 0);
    }

    {
        ShadowSchedule schedule;
        const ShadowCascades fitted = fitShadowCascades(makeCamera({ 0.0f, 70.0f, 0.0f }, 0.0f, 0.0f), towardsSun, {}, kResolution);
        for (int frame = 0; frame < 8; ++frame)
            assert(schedule.plan(fitted, towardsSun, false).redraw == 0xF);
    }

    {
        ShadowSchedule schedule;
        const CameraView camera = makeCamera({ 3.0f, 70.0f, 5.0f }, 0.3f, -0.2f);
        const ShadowCascades fitted = fitShadowCascades(camera, towardsSun, {}, kResolution);
        for (int frame = 0; frame < 8; ++frame)
            schedule.plan(fitted, towardsSun, true);

        const glm::vec3 turned = glm::normalize(towardsSun + glm::vec3(0.05f, 0.0f, 0.0f));
        const ShadowCascades fittedTurned = fitShadowCascades(camera, turned, {}, kResolution);
        assert(schedule.plan(fittedTurned, turned, true).redraw == 0xF);

        const glm::vec3 high = camera.position + turned * 600.0f;
        const std::array<Aabb, 1> casters{ Aabb{ high - 1.0f, high + 1.0f } };
        const ShadowCascades deeper = fitShadowCascades(camera, turned, casters, kResolution);
        assert(deeper.depthRange != fittedTurned.depthRange);
        assert(schedule.plan(deeper, turned, true).redraw == 0xF);
    }

    struct Path {
        const char* name;
        float speed;
        float turn;
    };
    for (const Path& path : { Path{ "walking", 4.3f, 0.5f }, Path{ "sprinting", 5.6f, 1.5f }, Path{ "flying", 30.0f, 2.5f },
                              Path{ "sprint turns", 9.0f, 6.0f } }) {
        ShadowSchedule schedule;
        std::array<unsigned, kShadowCascadeCount> drawn{};
        constexpr int kFrames = 1200;
        constexpr float kDelta = 1.0f / 60.0f;
        glm::vec3 position{ 3.0f, 70.0f, 5.0f };
        float yaw = 0.0f;
        for (int frame = 0; frame < kFrames; ++frame) {
            const float moment = static_cast<float>(frame);
            yaw += path.turn * kDelta;
            const float pitch = 0.4f * std::sin(moment * 0.013f);
            CameraView camera = makeCamera(position, yaw, pitch);
            position += glm::normalize(glm::vec3(std::cos(moment * 0.002f), std::sin(moment * 0.003f) * 0.2f, std::sin(moment * 0.002f))) *
                        path.speed * kDelta;
            const float sunAngle = 0.5f + moment * kDelta * 0.0058f;
            const glm::vec3 sun = glm::normalize(glm::vec3(std::cos(sunAngle), std::sin(sunAngle), 0.2f));
            const ShadowCascades fitted = fitShadowCascades(camera, sun, {}, kResolution);
            const ShadowSchedule::Plan plan = schedule.plan(fitted, sun, true);
            for (std::uint32_t cascade = 0; cascade < kShadowCascadeCount; ++cascade)
                drawn[cascade] += (plan.redraw >> cascade) & 1u;
            assertCoversSlices(camera, plan, random, path.name, frame);
        }
        const unsigned total = drawn[0] + drawn[1] + drawn[2] + drawn[3];
        std::cout << path.name << ": cascades drawn " << drawn[0] << ' ' << drawn[1] << ' ' << drawn[2] << ' ' << drawn[3] << " of "
                  << kFrames << " frames each (" << 100u * total / (4u * kFrames) << "% of the work)\n";
        assert(drawn[0] == kFrames && drawn[1] == kFrames);
    }

    std::cout << "Shadow schedule smoke passed\n";
    return 0;
}
