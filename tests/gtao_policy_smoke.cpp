#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/GtaoPolicy.hpp"

#include <cassert>
#include <cmath>
#include <limits>

namespace {
void expectNear(float actual, float expected)
{
    assert(std::abs(actual - expected) < 1.0e-6f);
}
}  // namespace

int main()
{
    using namespace Engine::Render;

    assert(kGtaoSampleRadiusPixels >= 24.0f && kGtaoSampleRadiusPixels <= 48.0f);
    assert(kGtaoRadiusWorld >= 0.7f && kGtaoRadiusWorld <= 1.0f);
    assert(kGtaoBias >= 0.0f && kGtaoBias < 1.0f);
    assert(kGtaoIntensity > 0.0f && kGtaoIntensity <= 1.0f);
    assert(kGtaoMinimumRawVisibility >= 0.60f && kGtaoMinimumRawVisibility <= 1.0f);
    assert(kGtaoDepthSigma > 0.0f);
    assert(kGtaoDirectionCount >= 8 && kGtaoDirectionCount <= 16);
    assert(kGtaoStepCount >= 5 && kGtaoStepCount <= 8);
    assert(kGtaoNearSampleExponent > 1.0f && kGtaoNearSampleExponent <= 2.0f);
    assert(kGtaoContactGain >= 1.0f && kGtaoContactGain <= 1.5f);
    assert(kGtaoLightingStrength > 0.0f && kGtaoLightingStrength <= 0.25f);
    assert(kDirectShadowStrength == 1.0f);
    assert(kVoxelAmbientStrength == 1.0f);

    // The full-strength raw AO value cannot remove more than the configured
    // fraction of indirect light.
    expectNear(applyGtaoLightingStrength(0.0f), 1.0f - kGtaoLightingStrength);
    expectNear(applyGtaoLightingStrength(0.5f), 1.0f - 0.5f * kGtaoLightingStrength);
    expectNear(applyGtaoLightingStrength(1.0f), 1.0f);

    // Invalid values must fail open rather than blackening the scene.
    expectNear(applyGtaoLightingStrength(-1.0f), 1.0f);
    expectNear(applyGtaoLightingStrength(2.0f), 1.0f);
    expectNear(applyGtaoLightingStrength(std::numeric_limits<float>::quiet_NaN()), 1.0f);

    // Material AO and GTAO compose only on the indirect diffuse term.
    expectNear(indirectDiffuseVisibility(1.0f, 1.0f), 1.0f);
    expectNear(indirectDiffuseVisibility(0.5f, 1.0f), 0.5f);
    expectNear(indirectDiffuseVisibility(1.0f, 0.0f), 1.0f - kGtaoLightingStrength);
    expectNear(indirectDiffuseVisibility(0.5f, 0.0f), 0.5f * (1.0f - kGtaoLightingStrength));
    expectNear(indirectDiffuseVisibility(std::numeric_limits<float>::quiet_NaN(), 1.0f), 1.0f);
}
