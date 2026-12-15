#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/ShadowProjection.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <stdexcept>

namespace {

std::array<float, 4> transform(const Engine::Render::ShadowProjectionMatrix& matrix, float x, float y, float z)
{
    // Column-major matrix multiplication, matching GLM's default convention.
    return {
        matrix[0] * x + matrix[4] * y + matrix[8] * z + matrix[12],
        matrix[1] * x + matrix[5] * y + matrix[9] * z + matrix[13],
        matrix[2] * x + matrix[6] * y + matrix[10] * z + matrix[14],
        matrix[3] * x + matrix[7] * y + matrix[11] * z + matrix[15],
    };
}

void expectNear(float actual, float expected)
{
    assert(std::abs(actual - expected) < 1.0e-5f);
}

}  // namespace

int main()
{
    // Deliberately use a large, non-zero Y center. This reproduces the old
    // failure: flipping m[1][1] without m[3][1] moves the shadow footprint.
    constexpr float left = -23.0f;
    constexpr float right = 41.0f;
    constexpr float bottom = 137.0f;
    constexpr float top = 201.0f;
    constexpr float nearDistance = 0.1f;
    constexpr float farDistance = 768.0f;
    constexpr float centerX = (left + right) * 0.5f;
    constexpr float centerY = (bottom + top) * 0.5f;

    const auto projection = Engine::Render::makeVulkanShadowOrthoRH_ZO(left, right, bottom, top, nearDistance, farDistance);

    const auto center = transform(projection, centerX, centerY, -10.0f);
    expectNear(center[0] / center[3], 0.0f);
    expectNear(center[1] / center[3], 0.0f);

    const auto topLeftNear = transform(projection, left, top, -nearDistance);
    expectNear(topLeftNear[0] / topLeftNear[3], -1.0f);
    expectNear(topLeftNear[1] / topLeftNear[3], -1.0f);
    expectNear(topLeftNear[2] / topLeftNear[3], 0.0f);

    const auto bottomRightFar = transform(projection, right, bottom, -farDistance);
    expectNear(bottomRightFar[0] / bottomRightFar[3], 1.0f);
    expectNear(bottomRightFar[1] / bottomRightFar[3], 1.0f);
    expectNear(bottomRightFar[2] / bottomRightFar[3], 1.0f);

    const auto inside = transform(projection, centerX + 8.0f, centerY - 12.0f, -300.0f);
    assert(inside[0] / inside[3] > -1.0f && inside[0] / inside[3] < 1.0f);
    assert(inside[1] / inside[3] > -1.0f && inside[1] / inside[3] < 1.0f);
    assert(inside[2] / inside[3] > 0.0f && inside[2] / inside[3] < 1.0f);

    bool rejectedInvalidBounds = false;
    try {
        (void)Engine::Render::makeVulkanShadowOrthoRH_ZO(1.0f, 1.0f, 0.0f, 1.0f, 0.1f, 1.0f);
    } catch (const std::invalid_argument&) {
        rejectedInvalidBounds = true;
    }
    assert(rejectedInvalidBounds);
}
