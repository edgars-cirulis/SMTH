// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/ShadowCascades.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <random>

using namespace Engine::Render;

namespace {

CameraView makeCamera(const glm::vec3& position, float yaw, float pitch)
{
    CameraView camera;
    camera.position = position;
    camera.forward = { std::cos(pitch) * std::cos(yaw), std::sin(pitch), std::cos(pitch) * std::sin(yaw) };
    camera.right = glm::normalize(glm::cross(camera.forward, glm::vec3(0.0f, 1.0f, 0.0f)));
    camera.up = glm::cross(camera.right, camera.forward);
    camera.fovRadians = glm::radians(70.0f);
    camera.aspect = 16.0f / 9.0f;
    camera.nearPlane = 0.1f;
    camera.farPlane = 1000.0f;
    return camera;
}

// Slab test of the segment from `from` along `direction` for t in [0, length].
bool segmentHitsBox(const glm::vec3& from, const glm::vec3& direction, float length, const Aabb& box)
{
    float entry = 0.0f;
    float exit = length;
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(direction[axis]) < 1.0e-9f) {
            if (from[axis] < box.min[axis] || from[axis] > box.max[axis])
                return false;
            continue;
        }
        float t0 = (box.min[axis] - from[axis]) / direction[axis];
        float t1 = (box.max[axis] - from[axis]) / direction[axis];
        if (t0 > t1)
            std::swap(t0, t1);
        entry = std::max(entry, t0);
        exit = std::min(exit, t1);
        if (entry > exit)
            return false;
    }
    return true;
}

}  // namespace

int main()
{
    std::mt19937 random(99);
    const auto uniform = [&](float low, float high) { return low + (high - low) * float(random() % 100001) / 100000.0f; };

    std::size_t hits = 0;
    std::size_t culled = 0;
    std::size_t kept = 0;

    for (int scene = 0; scene < 40; ++scene) {
        const CameraView camera = makeCamera({ uniform(-100.0f, 100.0f), uniform(20.0f, 120.0f), uniform(-100.0f, 100.0f) },
                                             uniform(-3.1f, 3.1f), uniform(-0.8f, 0.5f));
        glm::vec3 sun(uniform(-1.0f, 1.0f), uniform(0.15f, 1.0f), uniform(-1.0f, 1.0f));
        sun = glm::normalize(sun);
        const ShadowCascades cascades = fitShadowCascades(camera, sun, {}, 2048);

        for (std::uint32_t cascade = 0; cascade < kShadowCascadeCount; ++cascade) {
            const glm::mat4 viewProj = cascades.viewProj[cascade];
            const glm::mat4 inverse = glm::inverse(viewProj);

            for (int box = 0; box < 400; ++box) {
                // A receiver point inside the cascade, and a box somewhere near it.
                const glm::vec4 clip(uniform(-1.0f, 1.0f), uniform(-1.0f, 1.0f), uniform(0.0f, 1.0f), 1.0f);
                const glm::vec4 world = inverse * clip;
                const glm::vec3 receiver = glm::vec3(world) / world.w;

                // Half of the boxes sit around the ray towards the sun, where they matter.
                const bool onRay = box % 2 == 0;
                const glm::vec3 spread = onRay ? glm::vec3(uniform(-6.0f, 6.0f), uniform(-6.0f, 6.0f), uniform(-6.0f, 6.0f))
                                               : glm::vec3(uniform(-60.0f, 60.0f), uniform(-40.0f, 40.0f), uniform(-60.0f, 60.0f));
                const glm::vec3 center = receiver + spread + sun * uniform(0.0f, onRay ? 300.0f : 150.0f);
                const glm::vec3 half(uniform(0.5f, 8.0f), uniform(0.5f, 8.0f), uniform(0.5f, 8.0f));
                const Aabb bounds{ center - half, center + half };

                const bool needed = cascadeNeedsCaster(viewProj, bounds);
                if (segmentHitsBox(receiver, sun, 600.0f, bounds)) {
                    // Soundness: anything between a receiver and the sun is drawn.
                    assert(needed);
                    ++hits;
                }
                needed ? ++kept : ++culled;
            }
        }
    }

    // And it does cull: boxes far to the side of the footprint are rejected.
    {
        const CameraView camera = makeCamera({ 0.0f, 70.0f, 0.0f }, 0.0f, -0.2f);
        const ShadowCascades cascades = fitShadowCascades(camera, glm::normalize(glm::vec3(0.3f, 1.0f, 0.2f)), {}, 2048);
        const Aabb far{ { 5000.0f, 0.0f, 5000.0f }, { 5016.0f, 16.0f, 5016.0f } };
        const Aabb nearBy{ { 4.0f, 60.0f, -2.0f }, { 12.0f, 70.0f, 2.0f } };
        for (std::uint32_t cascade = 0; cascade < kShadowCascadeCount; ++cascade)
            assert(!cascadeNeedsCaster(cascades.viewProj[cascade], far));
        assert(cascadeNeedsCaster(cascades.viewProj[0], nearBy));
    }

    assert(hits > 2000);
    assert(culled > 2000 && kept > 2000);
    std::cout << "Shadow cull smoke passed: " << hits << " blocking boxes kept, " << culled << " of " << culled + kept << " boxes culled\n";
    return 0;
}
