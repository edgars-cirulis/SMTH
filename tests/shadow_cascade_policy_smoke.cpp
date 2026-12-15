#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/ShadowCascadePolicy.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <initializer_list>

namespace {
void expectNear(float actual, float expected)
{
    assert(std::abs(actual - expected) < 1.0e-5f);
}
}  // namespace

int main()
{
    // Every next cascade must cover exactly the previous cascade's transition
    // start, otherwise blending samples outside its receiver footprint.
    constexpr std::array<std::array<float, 3>, 4> intervals{ {
        { { 0.1f, 11.6f, 8.15f } },
        { { 11.6f, 24.7f, 20.77f } },
        { { 24.7f, 43.0f, 37.51f } },
        { { 43.0f, 128.0f, 102.5f } },
    } };

    for (const auto& interval : intervals) {
        const float blendStart = Engine::Render::cascadeBlendStart(interval[0], interval[1], Engine::Render::kShadowCascadeBlendFraction);
        expectNear(blendStart, interval[2]);
        assert(blendStart > interval[0]);
        assert(blendStart < interval[1]);
    }

    // Small caster additions inside one quantum do not change the normalized
    // depth mapping. Bounds are always rounded outward and include padding.
    const auto first = Engine::Render::quantizeShadowDepthRange(-73.0f, 91.0f, 32.0f, 64.0f);
    const auto slightlyExpanded = Engine::Render::quantizeShadowDepthRange(-74.0f, 92.0f, 32.0f, 64.0f);
    expectNear(first.minimum, -128.0f);
    expectNear(first.maximum, 128.0f);
    expectNear(slightlyExpanded.minimum, first.minimum);
    expectNear(slightlyExpanded.maximum, first.maximum);
    assert(first.minimum <= -105.0f);
    assert(first.maximum >= 123.0f);

    // The maximum clamp applied by the policy must remain the same for CPU
    // receiver expansion and the GLSL transition fraction.
    expectNear(Engine::Render::cascadeBlendStart(10.0f, 20.0f, 0.9f), 16.5f);

    // Nearest-sampled PCF uses integer texel spacing. The same resolution is
    // used for every layer, so no cascade can collapse fractional taps.
    expectNear(Engine::Render::shadowPcfTexelStep(2048), 1.0f / 2048.0f);
    expectNear(Engine::Render::shadowPcfTexelStep(1024), 1.0f / 1024.0f);
    bool rejectedZeroResolution = false;
    try {
        (void)Engine::Render::shadowPcfTexelStep(0);
    } catch (const std::invalid_argument&) {
        rejectedZeroResolution = true;
    }
    assert(rejectedZeroResolution);
}
