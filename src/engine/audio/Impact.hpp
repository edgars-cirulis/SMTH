#pragma once

#include "Dsp.hpp"
#include "SoundMaterial.hpp"

#include <array>
#include <vector>

namespace Engine::Audio {
struct Mode {
    float hertz = 0.0f;
    float seconds = 0.0f;
    float gain = 0.0f;
};

struct Grains {
    float perStrike = 0.0f;
    float lowHertz = 0.0f;
    float highHertz = 0.0f;
    float shortest = 0.0f;
    float longest = 0.0f;
    float spread = 0.0f;
    float gain = 0.0f;
};

struct Hiss {
    float lowHertz = 0.0f;
    float highHertz = 0.0f;
    float attack = 0.0f;
    float decay = 0.0f;
    float gain = 0.0f;
    float roughness = 0.0f;
};

struct ImpactRecipe {
    Mode thud;
    std::array<Mode, 7> modes{};
    Grains grains;
    Hiss hiss;
    float click = 0.0f;
    float clickHertz = 0.0f;
    float debris = 0.0f;
    float debrisPitch = 1.0f;
    float debrisSpread = 0.0f;
};

const ImpactRecipe& impactRecipe(SoundMaterial material) noexcept;

struct Strike {
    float start = 0.0f;
    float weight = 1.0f;
    float pitch = 1.0f;
    float thud = 1.0f;
    float grains = 1.0f;
    float spread = 1.0f;
    float hiss = 1.0f;
    float ring = 1.0f;
    float detune = 0.035f;
};

void addMode(std::vector<float>& out, float start, const Mode& mode, float phase = 0.0f);
void addBubble(std::vector<float>& out, float start, float hertz, float gain);
void addStrike(std::vector<float>& out, const ImpactRecipe& recipe, const Strike& strike, Random& random);

void fadeEdges(std::vector<float>& samples, float fadeIn, float fadeOut);
void removeRumble(std::vector<float>& samples, float hertz);
float loudness(const std::vector<float>& samples);
void softenPeaks(std::vector<float>& samples, float highestPeak);
void levelTo(std::vector<float>& samples, float wantedLoudness, float highestPeak);
}
