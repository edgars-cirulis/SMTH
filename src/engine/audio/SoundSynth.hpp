#pragma once

#include "SoundMaterial.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Engine::Audio {
struct Clip {
    std::vector<float> samples;
    int channels = 1;

    std::size_t frames() const noexcept { return samples.size() / static_cast<std::size_t>(channels); }
};

Clip makeStep(SoundMaterial material, std::uint32_t seed);
Clip makePlace(SoundMaterial material, std::uint32_t seed);
Clip makeBreak(SoundMaterial material, std::uint32_t seed);

Clip makeDoorOpen(std::uint32_t seed);
Clip makeDoorClose(std::uint32_t seed);

Clip makeSplash(float size, std::uint32_t seed);
Clip makeSwimStroke(std::uint32_t seed);

Clip makeThunder(float distance, std::uint32_t seed);

Clip makeRainLoop(std::uint32_t seed);
Clip makeRoofRainLoop(std::uint32_t seed);
Clip makeWindLoop(std::uint32_t seed);
Clip makeUnderwaterLoop(std::uint32_t seed);
}
