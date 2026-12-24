#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/TemporalMath.hpp"

#include <cassert>
#include <cmath>
#include <set>
#include <utility>

using namespace Engine::Render;

namespace {
glm::vec2 toNdc(const glm::mat4& matrix, const glm::vec3& point)
{
    const glm::vec4 clip = matrix * glm::vec4(point, 1.0f);
    return glm::vec2(clip.x, clip.y) / clip.w;
}

glm::mat4 makeProjection(float aspect)
{
    glm::mat4 projection = glm::perspectiveRH_ZO(glm::radians(70.0f), aspect, 0.1f, 1000.0f);
    projection[1][1] *= -1.0f;
    return projection;
}

bool near(glm::vec2 a, glm::vec2 b, float epsilon = 1.0e-4f)
{
    return std::abs(a.x - b.x) < epsilon && std::abs(a.y - b.y) < epsilon;
}
}

int main()
{
    {
        std::set<std::pair<int, int>> seen;
        for (std::uint32_t frame = 0; frame < kJitterPhases * 3; ++frame) {
            const glm::vec2 jitter = jitterOffset(frame);
            assert(jitter.x > -0.5f && jitter.x < 0.5f && jitter.y > -0.5f && jitter.y < 0.5f);
            assert(jitterOffset(frame) == jitterOffset(frame + kJitterPhases));
            seen.insert({ static_cast<int>(jitter.x * 1000.0f), static_cast<int>(jitter.y * 1000.0f) });
        }
        assert(seen.size() == kJitterPhases);
    }

    {
        const glm::mat4 projection = makeProjection(16.0f / 9.0f);
        const glm::vec3 point{ 3.0f, -2.0f, -20.0f };
        const glm::vec2 plain = toNdc(projection, point);
        const glm::vec2 shifted = toNdc(jitteredProjection(projection, { 0.25f, -0.25f }, 1920, 1080), point);
        assert(near(shifted - plain, { 2.0f * 0.25f / 1920.0f, -2.0f * 0.25f / 1080.0f }));
        const glm::vec4 clipPlain = projection * glm::vec4(point, 1.0f);
        const glm::vec4 clipShifted = jitteredProjection(projection, { 0.25f, -0.25f }, 1920, 1080) * glm::vec4(point, 1.0f);
        assert(std::abs(clipPlain.z / clipPlain.w - clipShifted.z / clipShifted.w) < 1.0e-6f);
    }

    {
        const glm::mat4 projection = makeProjection(1.5f);
        const glm::mat4 previousView = glm::lookAt(glm::vec3(1.0f, 2.0f, 3.0f), glm::vec3(1.0f, 2.0f, 0.0f), glm::vec3(0, 1, 0));
        const glm::mat4 currentView = glm::lookAt(glm::vec3(1.4f, 2.1f, 2.5f), glm::vec3(2.0f, 2.0f, -1.0f), glm::vec3(0, 1, 0));
        const glm::mat4 reproject = reprojectionMatrix(projection, previousView, glm::vec3(0.0f), currentView);
        for (const glm::vec3 world : { glm::vec3(0.5f, 1.0f, -6.0f), glm::vec3(4.0f, 3.0f, -9.0f), glm::vec3(-1.0f, 0.0f, -2.0f) }) {
            const glm::vec4 viewPoint = currentView * glm::vec4(world, 1.0f);
            const glm::vec4 clip = reproject * viewPoint;
            const glm::vec2 expected = toNdc(projection * previousView, world);
            assert(near(glm::vec2(clip.x, clip.y) / clip.w, expected));
        }
        const glm::mat4 same = reprojectionMatrix(projection, currentView, glm::vec3(0.0f), currentView);
        const glm::vec3 world{ 2.0f, 1.0f, -5.0f };
        const glm::vec4 clip = same * (currentView * glm::vec4(world, 1.0f));
        assert(near(glm::vec2(clip.x, clip.y) / clip.w, toNdc(projection * currentView, world)));
    }

    {
        const glm::mat4 projection = makeProjection(16.0f / 9.0f);
        const glm::mat4 view = glm::lookAt(glm::vec3(5.0f, 70.0f, 5.0f), glm::vec3(8.0f, 68.0f, -4.0f), glm::vec3(0, 1, 0));
        const glm::vec3 world{ 9.0f, 66.0f, -12.0f };
        const glm::vec4 viewPoint = view * glm::vec4(world, 1.0f);
        const glm::vec2 pixel = toNdc(projection, glm::vec3(viewPoint));
        for (std::uint32_t frame = 0; frame < kJitterPhases; ++frame) {
            const glm::mat4 steady = reprojectionMatrix(projection, view, glm::vec3(0.0f), view);
            const glm::vec4 clip = steady * viewPoint;
            assert(near(glm::vec2(clip.x, clip.y) / clip.w, pixel, 1.0e-5f));

            const glm::mat4 jittered = jitteredProjection(projection, jitterOffset(frame + 1), 1280, 720);
            const glm::mat4 drifting = reprojectionMatrix(jittered, view, glm::vec3(0.0f), view);
            const glm::vec4 driftClip = drifting * viewPoint;
            const glm::vec2 drift = glm::vec2(driftClip.x, driftClip.y) / driftClip.w - pixel;
            assert(std::abs(drift.x) > 1.0e-4f || std::abs(drift.y) > 1.0e-4f);
        }
    }

    {
        const glm::mat4 projection = makeProjection(1.0f);
        const glm::vec3 previousEye{ 15.0f, 70.0f, 4.0f };
        const glm::vec3 forward{ 0.0f, 0.0f, -1.0f };
        const glm::mat4 previousView = glm::lookAt(previousEye, previousEye + forward, glm::vec3(0, 1, 0));
        const glm::vec3 currentEye = previousEye - glm::vec3(16.0f, 0.0f, 0.0f);
        const glm::mat4 currentView = glm::lookAt(currentEye, currentEye + forward, glm::vec3(0, 1, 0));
        const glm::mat4 reproject = reprojectionMatrix(projection, previousView, glm::vec3(16.0f, 0.0f, 0.0f), currentView);
        const glm::vec3 worldInCurrentOrigin{ -3.0f, 70.0f, -10.0f };
        const glm::vec4 clip = reproject * (currentView * glm::vec4(worldInCurrentOrigin, 1.0f));
        const glm::vec3 worldInPreviousOrigin = worldInCurrentOrigin + glm::vec3(16.0f, 0.0f, 0.0f);
        assert(near(glm::vec2(clip.x, clip.y) / clip.w, toNdc(projection * previousView, worldInPreviousOrigin)));
    }
    return 0;
}
