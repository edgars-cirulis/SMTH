#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/LightingPolicy.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

int main()
{
    using namespace Engine::Render;

    assert(kGroundIrradiance.r > 0.0f && kGroundIrradiance.g > 0.0f && kGroundIrradiance.b > 0.0f);
    assert(kSkyIrradiance.r > kGroundIrradiance.r);
    assert(kSkyIrradiance.g > kGroundIrradiance.g);
    assert(kSkyIrradiance.b > kGroundIrradiance.b);
    // Lighting V3's calibrated sky/ground balance is intentionally preserved.
    assert(kGroundIrradiance.r == 0.52f && kGroundIrradiance.g == 0.60f && kGroundIrradiance.b == 0.70f);
    assert(kSkyIrradiance.r == 1.10f && kSkyIrradiance.g == 1.26f && kSkyIrradiance.b == 1.48f);
    assert(kFoliageAmbientBoost > 1.0f && kFoliageAmbientBoost <= 1.5f);
    assert(kFoliageTransmissionStrength >= 0.0f && kFoliageTransmissionStrength <= 0.1f);
    assert(kHemisphereBlendPower > 0.0f && kHemisphereBlendPower <= 2.0f);
    assert(kVoxelAoMinimumVisibility >= 0.75f && kVoxelAoMinimumVisibility < 1.0f);
    assert(kGtaoLightingStrength >= 0.0f && kGtaoLightingStrength <= 0.25f);

    assert(hemisphereFactor(-1.0f) == 0.0f);
    assert(std::abs(hemisphereFactor(0.0f) - 0.5f) < 1.0e-6f);
    assert(hemisphereFactor(1.0f) == 1.0f);

    // Worst-case AO may darken indirect illumination, but must never erase it.
    const float worstCase = composeIndirectDiffuseVisibility(1.0f, 0.0f, 0.0f);
    assert(worstCase >= kVoxelAoMinimumVisibility * (1.0f - kGtaoLightingStrength));
    assert(worstCase > 0.58f);
    assert(composeIndirectDiffuseVisibility(1.0f, 1.0f, 1.0f) == 1.0f);
    assert(composeIndirectDiffuseVisibility(-1.0f, 1.0f, 1.0f) == 1.0f);

    std::cout << "Lighting policy smoke passed: worstCaseIndirectVisibility=" << worstCase << '\n';
    return 0;
}
