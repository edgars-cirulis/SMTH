// These smoke tests use assert for both checks and setup; keep assertions
// active even when the project is configured as Release/RelWithDebInfo.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/Frustum.hpp"
#include "game/Camera.hpp"

#include <cassert>
#include <cmath>

int main()
{
    Camera camera;
    const glm::mat4 projection = camera.projMatrix(16.0f / 9.0f);

    // Vulkan zero-to-one depth: near maps to 0 and far maps to 1.
    const glm::vec4 nearClip = projection * glm::vec4(0.0f, 0.0f, -0.1f, 1.0f);
    const glm::vec4 farClip = projection * glm::vec4(0.0f, 0.0f, -2000.0f, 1.0f);
    assert(std::abs(nearClip.z / nearClip.w) < 1.0e-4f);
    assert(std::abs((farClip.z / farClip.w) - 1.0f) < 1.0e-4f);

    // Test the extracted Vulkan frustum using view-space coordinates.
    const FrustumPlanes frustum = makeFrustumPlanes(projection);
    const auto pointIntersects = [&](const glm::vec3& point) { return frustumIntersectsAABB(frustum, point, point); };

    assert(pointIntersects({ 0.0f, 0.0f, -1.0f }));
    assert(pointIntersects({ 0.0f, 0.0f, -1999.0f }));
    assert(pointIntersects({ 0.0f, 0.5f, -1.0f }));
    assert(pointIntersects({ 0.0f, -0.5f, -1.0f }));
    assert(!pointIntersects({ 0.0f, 0.0f, -0.05f }));    // before near plane
    assert(!pointIntersects({ 0.0f, 0.0f, -2100.0f }));  // beyond far plane
    assert(!pointIntersects({ 100.0f, 0.0f, -1.0f }));   // outside right plane
    assert(!pointIntersects({ 0.0f, 100.0f, -1.0f }));   // outside vertical plane
    assert(!pointIntersects({ 0.0f, -100.0f, -1.0f }));  // outside opposite vertical plane
}
