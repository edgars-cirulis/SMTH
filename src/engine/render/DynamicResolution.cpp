#include "DynamicResolution.hpp"

#include <algorithm>
#include <cmath>

namespace Engine::Render {
namespace {
float scaleFor(float scale, float gpuMs, float wantedMs)
{
    return scale * std::sqrt(wantedMs / std::max(gpuMs, 0.01f));
}

float roundDownToStep(float value)
{
    return std::floor(value / DynamicResolution::kStep + 1.0e-4f) * DynamicResolution::kStep;
}
}

DynamicResolution::DynamicResolution(float maxScale, float targetFrameMs) noexcept
    : maxScale(roundDownToStep(std::max(maxScale, 0.5f)))
    , lowest(std::max(0.25f, roundDownToStep(std::max(maxScale, 0.5f) * kLowestFraction)))
    , targetMs(std::max(targetFrameMs, 1.0f))
    , current(this->maxScale)
{}

float DynamicResolution::update(float gpuMs, float seconds) noexcept
{
    sinceChange += seconds;
    if (gpuMs <= 0.0f) {
        slowFor = spareFor = 0.0f;
        return current;
    }

    const bool slow = gpuMs > targetMs * 1.04f;
    const float afterStepUp = gpuMs * std::pow((current + kStep) / current, 2.0f);
    const bool spare = current < maxScale && afterStepUp < targetMs * 0.90f;
    slowFor = slow ? slowFor + seconds : 0.0f;
    spareFor = spare ? spareFor + seconds : 0.0f;

    if (sinceChange < kMinSecondsBetweenChanges)
        return current;

    if (slowFor >= 0.25f && current > lowest) {
        const float wanted = roundDownToStep(scaleFor(current, gpuMs, targetMs * 0.94f));
        current = std::clamp(std::min(wanted, current - kStep), lowest, maxScale);
        sinceChange = slowFor = spareFor = 0.0f;
    } else if (spareFor >= kSecondsToSpareBeforeRaising) {
        current = std::min(current + kStep, maxScale);
        sinceChange = slowFor = spareFor = 0.0f;
    }
    return current;
}
}
