#pragma once

#include "SoundSynth.hpp"

namespace Engine::Audio {
Clip makeThunderCrack(std::uint32_t seed);
Clip makeThunderRoll(std::uint32_t seed);
Clip makeThunderRumble(std::uint32_t seed);
}
