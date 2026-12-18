#include "ShadowCascades.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include <glm/gtc/matrix_transform.hpp>

namespace Engine::Render {

namespace {

// 0 splits the range uniformly, 1 logarithmically.
constexpr float kSplitLambda = 0.65f;
constexpr float kMinRadius = 8.0f;
constexpr float kFilterMargin = 2.0f;
constexpr float kDepthPadding = 32.0f;
constexpr float kDepthQuantum = 64.0f;
constexpr float kLightNear = 0.1f;

using Corners = std::array<glm::vec3, 8>;

Corners frustumSlice(const CameraView& camera, float nearDepth, float farDepth)
{
    const glm::vec3 forward = glm::normalize(camera.forward);
    const glm::vec3 right = glm::normalize(camera.right);
    const glm::vec3 up = glm::normalize(camera.up);
    const float tanHalfFov = std::tan(std::clamp(camera.fovRadians, 0.1f, 3.0f) * 0.5f);
    const float aspect = std::max(camera.aspect, 0.1f);

    Corners corners;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const float depth = (i & 4) ? farDepth : nearDepth;
        const float halfHeight = tanHalfFov * depth;
        const float halfWidth = halfHeight * aspect;
        const glm::vec3 center = camera.position + forward * depth;
        corners[i] = center + right * ((i & 1) ? halfWidth : -halfWidth) + up * ((i & 2) ? halfHeight : -halfHeight);
    }
    return corners;
}

Aabb boundsIn(const glm::mat4& space, const Corners& corners)
{
    Aabb bounds{ glm::vec3(std::numeric_limits<float>::max()), glm::vec3(std::numeric_limits<float>::lowest()) };
    for (const glm::vec3& corner : corners) {
        const glm::vec3 point{ space * glm::vec4(corner, 1.0f) };
        bounds.min = glm::min(bounds.min, point);
        bounds.max = glm::max(bounds.max, point);
    }
    return bounds;
}

// The bounds of a box after an affine map: the centre goes through the map and the half sizes grow by
// the absolute values of its rows. The same as taking the eight corners, at a fraction of the work.
Aabb transformedBounds(const glm::mat4& space, const Aabb& box)
{
    const glm::vec3 center = (box.min + box.max) * 0.5f;
    const glm::vec3 half = (box.max - box.min) * 0.5f;
    const glm::vec3 mapped{ space * glm::vec4(center, 1.0f) };
    glm::vec3 reach(0.0f);
    for (int axis = 0; axis < 3; ++axis)
        reach += glm::abs(glm::vec3(space[axis])) * half[axis];
    return { mapped - reach, mapped + reach };
}

// Rotation invariant, so that turning the camera does not resize the map.
float enclosingRadius(const Corners& corners)
{
    glm::vec3 center(0.0f);
    for (const glm::vec3& corner : corners)
        center += corner;
    center /= 8.0f;

    float radius = kMinRadius;
    for (const glm::vec3& corner : corners)
        radius = std::max(radius, glm::length(corner - center));
    return std::ceil(radius * 16.0f) / 16.0f;
}

}  // namespace

DepthRange quantizeDepthRange(float minimum, float maximum)
{
    return {
        std::floor((minimum - kDepthPadding) / kDepthQuantum) * kDepthQuantum,
        std::ceil((maximum + kDepthPadding) / kDepthQuantum) * kDepthQuantum,
    };
}

glm::mat4 makeShadowProjection(float left, float right, float bottom, float top, float nearDistance, float farDistance)
{
    glm::mat4 projection = glm::orthoRH_ZO(left, right, bottom, top, nearDistance, farDistance);
    // Flip Y. The box is usually off centre, so the translation flips as well.
    projection[1][1] = -projection[1][1];
    projection[3][1] = -projection[3][1];
    return projection;
}

ShadowCascades fitShadowCascades(const CameraView& camera,
                                 const glm::vec3& towardsSun,
                                 std::span<const Aabb> casters,
                                 std::uint32_t resolution)
{
    const float cameraNear = std::max(camera.nearPlane, 0.01f);
    const float cameraFar = std::max(cameraNear + 1.0f, std::min(camera.farPlane, kShadowDistance));
    const glm::vec3 light = glm::length(towardsSun) > 1.0e-4f ? glm::normalize(towardsSun) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 lightUp = std::abs(light.y) > 0.95f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    // Rotation only: receivers and casters are fitted in the same frame.
    const glm::mat4 lightRotation = glm::lookAt(glm::vec3(0.0f), -light, lightUp);

    ShadowCascades result;
    std::array<Aabb, kShadowCascadeCount> footprints;  // Light-space x/y covered by each map.
    float minDepth = std::numeric_limits<float>::max();
    float maxDepth = std::numeric_limits<float>::lowest();

    float previousSplit = cameraNear;
    for (std::uint32_t cascade = 0; cascade < kShadowCascadeCount; ++cascade) {
        const float fraction = float(cascade + 1) / float(kShadowCascadeCount);
        const float logarithmic = cameraNear * std::pow(cameraFar / cameraNear, fraction);
        const float uniform = cameraNear + (cameraFar - cameraNear) * fraction;
        const float split = kSplitLambda * logarithmic + (1.0f - kSplitLambda) * uniform;
        result.splits[static_cast<int>(cascade)] = split;

        float sliceNear = previousSplit;
        if (cascade > 0) {
            const float previousStart = cascade == 1 ? cameraNear : result.splits[static_cast<int>(cascade) - 1];
            sliceNear = cascadeBlendStart(previousStart, previousSplit);
        }
        previousSplit = split;

        const Corners slice = frustumSlice(camera, sliceNear, split);
        const Aabb receiver = boundsIn(lightRotation, slice);
        minDepth = std::min(minDepth, receiver.min.z);
        maxDepth = std::max(maxDepth, receiver.max.z);

        // Snap the centre to whole texels so shadow edges do not crawl.
        const float halfExtent = enclosingRadius(slice) + kFilterMargin;
        const float texel = (halfExtent * 2.0f) / float(resolution);
        const float centerX = std::round(((receiver.min.x + receiver.max.x) * 0.5f) / texel) * texel;
        const float centerY = std::round(((receiver.min.y + receiver.max.y) * 0.5f) / texel) * texel;
        footprints[cascade] = { { centerX - halfExtent, centerY - halfExtent, 0.0f },
                                { centerX + halfExtent, centerY + halfExtent, 0.0f } };
    }

    // Casters outside the view still shadow it: widen the depth range for every
    // box that overlaps one of the footprints.
    for (const Aabb& caster : casters) {
        const Aabb bounds = transformedBounds(lightRotation, caster);
        const bool overlaps = std::any_of(footprints.begin(), footprints.end(), [&](const Aabb& footprint) {
            return bounds.max.x >= footprint.min.x && bounds.min.x <= footprint.max.x && bounds.max.y >= footprint.min.y &&
                   bounds.min.y <= footprint.max.y;
        });
        if (overlaps) {
            minDepth = std::min(minDepth, bounds.min.z);
            maxDepth = std::max(maxDepth, bounds.max.z);
        }
    }

    const DepthRange range = quantizeDepthRange(minDepth, maxDepth);
    const float eyeDistance = range.maximum + kLightNear;
    const float farDistance = std::max(kLightNear + 1.0f, eyeDistance - range.minimum);
    const glm::vec3 eye = light * eyeDistance;
    const glm::mat4 lightView = glm::lookAt(eye, eye - light, lightUp);
    result.depthRange = farDistance - kLightNear;

    for (std::uint32_t cascade = 0; cascade < kShadowCascadeCount; ++cascade) {
        const Aabb& footprint = footprints[cascade];
        result.viewProj[cascade] =
            makeShadowProjection(footprint.min.x, footprint.max.x, footprint.min.y, footprint.max.y, kLightNear, farDistance) * lightView;
    }
    return result;
}

bool cascadeNeedsCaster(const glm::mat4& cascadeViewProj, const Aabb& box, float margin)
{
    // Orthographic: w is 1, so x and y are already clip coordinates. The box is outside if it lies
    // beyond one of the four edges, which is when its centre is further from the middle than its reach.
    const float limit = 1.0f + margin;
    const glm::vec3 center = (box.min + box.max) * 0.5f;
    const glm::vec3 half = (box.max - box.min) * 0.5f;
    for (int row = 0; row < 2; ++row) {
        const float middle = cascadeViewProj[0][row] * center.x + cascadeViewProj[1][row] * center.y + cascadeViewProj[2][row] * center.z +
                             cascadeViewProj[3][row];
        const float reach = std::abs(cascadeViewProj[0][row]) * half.x + std::abs(cascadeViewProj[1][row]) * half.y +
                            std::abs(cascadeViewProj[2][row]) * half.z;
        if (middle + reach < -limit || middle - reach > limit)
            return false;
    }
    return true;
}

}  // namespace Engine::Render
