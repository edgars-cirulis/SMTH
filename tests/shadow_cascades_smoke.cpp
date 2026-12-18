// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/ShadowCascades.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Engine::Render;

namespace {

bool near(float value, float expected, float tolerance = 1.0e-4f)
{
    return std::abs(value - expected) <= tolerance;
}

}  // namespace

int main()
{
    // An off-centre box must still map onto the whole clip volume, with Vulkan's
    // downward y axis.
    const glm::mat4 projection = makeShadowProjection(2.0f, 10.0f, -3.0f, 5.0f, 0.1f, 100.0f);
    const glm::vec4 lowLeftNear = projection * glm::vec4(2.0f, -3.0f, -0.1f, 1.0f);
    const glm::vec4 topRightFar = projection * glm::vec4(10.0f, 5.0f, -100.0f, 1.0f);
    assert(near(lowLeftNear.x, -1.0f) && near(lowLeftNear.y, 1.0f) && near(lowLeftNear.z, 0.0f));
    assert(near(topRightFar.x, 1.0f) && near(topRightFar.y, -1.0f) && near(topRightFar.z, 1.0f));

    static_assert(cascadeBlendStart(10.0f, 20.0f) == 17.0f);
    assert(near(cascadeBlendStart(0.1f, 11.6f), 8.15f));
    assert(near(cascadeBlendStart(43.0f, 128.0f), 102.5f));

    // Small movements of the bounds leave the quantized depth range alone.
    for (const DepthRange range : { quantizeDepthRange(-73.0f, 91.0f), quantizeDepthRange(-74.0f, 92.0f) })
        assert(range.minimum == -128.0f && range.maximum == 128.0f);

    CameraView camera;
    camera.position = { 3.0f, 70.0f, 5.0f };
    camera.forward = { 0.0f, 0.0f, -1.0f };
    camera.right = { 1.0f, 0.0f, 0.0f };
    camera.up = { 0.0f, 1.0f, 0.0f };
    camera.fovRadians = glm::radians(70.0f);
    camera.aspect = 16.0f / 9.0f;
    const glm::vec3 towardsSun = glm::normalize(glm::vec3(0.35f, 0.85f, 0.15f));

    const ShadowCascades cascades = fitShadowCascades(camera, towardsSun, {}, 2048);
    assert(near(cascades.splits.w, kShadowDistance, 1.0e-2f));
    assert(cascades.depthRange > 0.0f);
    float previous = camera.nearPlane;
    for (int i = 0; i < int(kShadowCascadeCount); ++i) {
        assert(cascades.splits[i] > previous);
        // The middle of each slice lands inside its own map.
        const float depth = (previous + cascades.splits[i]) * 0.5f;
        const glm::vec4 clip = cascades.viewProj[i] * glm::vec4(camera.position + camera.forward * depth, 1.0f);
        assert(std::abs(clip.x) <= 1.0f && std::abs(clip.y) <= 1.0f);
        assert(clip.z >= 0.0f && clip.z <= 1.0f);
        previous = cascades.splits[i];
    }

    // Where cascade N fades into N + 1 (the last kCascadeBlendFraction of its
    // range, as in shadow_sampling.glsl), cascade N + 1 must already be on the map,
    // or the fade is skipped and a hard seam shows.
    const float tanHalf = std::tan(camera.fovRadians * 0.5f);
    for (int i = 1; i < int(kShadowCascadeCount); ++i) {
        const float start = i == 1 ? camera.nearPlane : cascades.splits[i - 2];
        const float end = cascades.splits[i - 1];
        for (const float depth : { cascadeBlendStart(start, end), end }) {
            for (const float sx : { -1.0f, 1.0f }) {
                for (const float sy : { -1.0f, 1.0f }) {
                    const glm::vec3 corner = camera.position + camera.forward * depth +
                                             camera.right * (sx * tanHalf * camera.aspect * depth) + camera.up * (sy * tanHalf * depth);
                    const glm::vec4 clip = cascades.viewProj[i] * glm::vec4(corner, 1.0f);
                    assert(std::abs(clip.x) <= 1.0f && std::abs(clip.y) <= 1.0f);
                }
            }
        }
    }

    // A caster high above the view, towards the sun, widens the depth range.
    const glm::vec3 high = camera.position + towardsSun * 500.0f;
    const std::array<Aabb, 1> casters{ Aabb{ high - 1.0f, high + 1.0f } };
    assert(fitShadowCascades(camera, towardsSun, casters, 2048).depthRange > cascades.depthRange);

    std::cout << "Shadow cascade smoke passed: depthRange=" << cascades.depthRange << '\n';
    return 0;
}
