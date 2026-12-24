#include "Impact.hpp"

namespace Engine::Audio {
namespace {
constexpr float kSoftestAttack = 0.0004f;
constexpr float kLoudnessWindow = 0.050f;
constexpr float kBubbleDamping = 2.4f;

constexpr std::array<ImpactRecipe, kSoundMaterialCount> kRecipes = [] {
    std::array<ImpactRecipe, kSoundMaterialCount> table{};
    const auto at = [&table](SoundMaterial material) -> ImpactRecipe& { return table[static_cast<std::size_t>(material)]; };
    at(SoundMaterial::Grass) = { .thud = { 82.0f, 0.075f, 0.30f },
                                 .grains = { 46.0f, 1700.0f, 6200.0f, 0.0020f, 0.0070f, 0.085f, 0.16f },
                                 .hiss = { 1100.0f, 5200.0f, 0.016f, 0.085f, 0.20f, 0.65f },
                                 .debris = 5.0f,
                                 .debrisPitch = 1.2f,
                                 .debrisSpread = 0.16f };
    at(SoundMaterial::Soil) = { .thud = { 96.0f, 0.085f, 0.55f },
                                .grains = { 26.0f, 600.0f, 2600.0f, 0.0030f, 0.0100f, 0.060f, 0.17f },
                                .hiss = { 180.0f, 1300.0f, 0.004f, 0.050f, 0.36f, 0.45f },
                                .debris = 7.0f,
                                .debrisPitch = 1.3f,
                                .debrisSpread = 0.20f };
    at(SoundMaterial::Gravel) = { .thud = { 112.0f, 0.055f, 0.26f },
                                  .grains = { 74.0f, 1100.0f, 4900.0f, 0.0040f, 0.0150f, 0.095f, 0.34f },
                                  .hiss = { 700.0f, 4200.0f, 0.006f, 0.075f, 0.14f, 0.85f },
                                  .debris = 9.0f,
                                  .debrisPitch = 1.25f,
                                  .debrisSpread = 0.24f };
    at(SoundMaterial::Sand) = { .thud = { 88.0f, 0.060f, 0.26f },
                                .grains = { 90.0f, 2600.0f, 8200.0f, 0.0010f, 0.0030f, 0.090f, 0.10f },
                                .hiss = { 1300.0f, 6800.0f, 0.014f, 0.105f, 0.30f, 0.55f },
                                .debris = 5.0f,
                                .debrisPitch = 1.1f,
                                .debrisSpread = 0.18f };
    at(SoundMaterial::Snow) = { .thud = { 92.0f, 0.050f, 0.20f },
                                .grains = { 120.0f, 480.0f, 2500.0f, 0.0030f, 0.0090f, 0.105f, 0.26f },
                                .hiss = { 350.0f, 1900.0f, 0.022f, 0.090f, 0.24f, 0.90f },
                                .debris = 5.0f,
                                .debrisPitch = 1.15f,
                                .debrisSpread = 0.17f };
    at(SoundMaterial::Stone) = { .thud = { 128.0f, 0.050f, 0.42f },
                                 .modes = { { { 415.0f, 0.040f, 0.20f },
                                              { 905.0f, 0.032f, 0.20f },
                                              { 1640.0f, 0.026f, 0.16f },
                                              { 2720.0f, 0.020f, 0.11f },
                                              { 4100.0f, 0.014f, 0.06f } } },
                                 .grains = { 9.0f, 1800.0f, 5200.0f, 0.0020f, 0.0060f, 0.040f, 0.10f },
                                 .hiss = { 1000.0f, 3800.0f, 0.002f, 0.028f, 0.10f, 0.50f },
                                 .click = 0.36f,
                                 .clickHertz = 3400.0f,
                                 .debris = 11.0f,
                                 .debrisPitch = 1.45f,
                                 .debrisSpread = 0.26f };
    at(SoundMaterial::Wood) = { .thud = { 104.0f, 0.095f, 0.46f },
                                .modes = { { { 176.0f, 0.130f, 0.34f },
                                             { 298.0f, 0.105f, 0.27f },
                                             { 472.0f, 0.080f, 0.20f },
                                             { 735.0f, 0.058f, 0.14f },
                                             { 1180.0f, 0.040f, 0.09f },
                                             { 1960.0f, 0.026f, 0.05f } } },
                                .grains = { 4.0f, 1400.0f, 3600.0f, 0.0020f, 0.0060f, 0.030f, 0.05f },
                                .hiss = { 300.0f, 1800.0f, 0.002f, 0.024f, 0.10f, 0.30f },
                                .click = 0.20f,
                                .clickHertz = 2200.0f,
                                .debris = 8.0f,
                                .debrisPitch = 1.60f,
                                .debrisSpread = 0.20f };
    at(SoundMaterial::Leaves) = { .thud = { 90.0f, 0.040f, 0.10f },
                                  .grains = { 88.0f, 2300.0f, 8600.0f, 0.0012f, 0.0045f, 0.115f, 0.20f },
                                  .hiss = { 1700.0f, 7200.0f, 0.020f, 0.095f, 0.17f, 0.80f },
                                  .debris = 6.0f,
                                  .debrisPitch = 1.1f,
                                  .debrisSpread = 0.20f };
    at(SoundMaterial::Cloth) = { .thud = { 78.0f, 0.070f, 0.44f },
                                 .hiss = { 140.0f, 1050.0f, 0.009f, 0.060f, 0.40f, 0.25f },
                                 .debris = 3.0f,
                                 .debrisPitch = 1.1f,
                                 .debrisSpread = 0.12f };
    at(SoundMaterial::Metal) = { .thud = { 118.0f, 0.060f, 0.34f },
                                 .modes = { { { 322.0f, 0.340f, 0.12f },
                                              { 787.0f, 0.300f, 0.13f },
                                              { 1346.0f, 0.240f, 0.11f },
                                              { 2071.0f, 0.180f, 0.09f },
                                              { 2958.0f, 0.130f, 0.06f },
                                              { 4170.0f, 0.090f, 0.04f },
                                              { 5630.0f, 0.060f, 0.02f } } },
                                 .hiss = { 1200.0f, 4600.0f, 0.001f, 0.018f, 0.08f, 0.40f },
                                 .click = 0.30f,
                                 .clickHertz = 4200.0f,
                                 .debris = 5.0f,
                                 .debrisPitch = 1.35f,
                                 .debrisSpread = 0.24f };
    at(SoundMaterial::Glass) = { .thud = { 136.0f, 0.040f, 0.26f },
                                 .modes = { { { 1240.0f, 0.090f, 0.13f },
                                              { 2465.0f, 0.110f, 0.13f },
                                              { 3870.0f, 0.090f, 0.10f },
                                              { 5290.0f, 0.070f, 0.07f },
                                              { 7150.0f, 0.045f, 0.04f } } },
                                 .hiss = { 2200.0f, 8200.0f, 0.001f, 0.014f, 0.08f, 0.40f },
                                 .click = 0.26f,
                                 .clickHertz = 5200.0f,
                                 .debris = 34.0f,
                                 .debrisPitch = 1.55f,
                                 .debrisSpread = 0.30f };
    return table;
}();

float smoothRise(float t) noexcept
{
    const float x = std::clamp(t, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

float grainAmplitude(Random& random) noexcept
{
    const float pick = random.unit();
    return 0.15f + 0.85f * pick * pick * pick;
}

void addClick(std::vector<float>& out, float start, float hertz, float gain, Random& random)
{
    StateFilter filter;
    filter.set(hertz, 0.7f);
    const std::size_t first = samplesIn(start);
    const float decay = perSampleDecay(0.006f);
    float level = gain;
    for (std::size_t i = first; i < out.size() && level > 0.0002f; ++i, level *= decay)
        out[i] += level * filter.band(random.noise());
}

void addHiss(std::vector<float>& out, const Hiss& hiss, const Strike& strike, Random& random)
{
    if (hiss.gain <= 0.0f || strike.hiss <= 0.0f)
        return;
    OnePole bottom;
    OnePole top;
    OnePole topAgain;
    OnePole flutter;
    bottom.setCutoff(hiss.lowHertz * strike.pitch);
    top.setCutoff(hiss.highHertz * strike.pitch);
    topAgain.setCutoff(hiss.highHertz * strike.pitch * 1.5f);
    flutter.setCutoff(260.0f);
    const float decay = perSampleDecay(hiss.decay * strike.spread * 2.2f);
    const float attack = hiss.attack * strike.spread;
    float level = hiss.gain * strike.hiss * strike.weight;
    const std::size_t first = samplesIn(strike.start);
    for (std::size_t i = first; i < out.size() && level > 0.0002f; ++i) {
        const float t = static_cast<float>(i - first) / kSampleRateF;
        const float rise = attack > 0.0f ? smoothRise(t / attack) : 1.0f;
        if (t > attack)
            level *= decay;
        const float crumble = std::max(0.0f, 1.0f + hiss.roughness * 9.0f * flutter.low(random.noise()));
        out[i] += level * rise * crumble * topAgain.low(top.low(bottom.high(random.noise())));
    }
}
}

const ImpactRecipe& impactRecipe(SoundMaterial material) noexcept
{
    return kRecipes[static_cast<std::size_t>(material)];
}

void addMode(std::vector<float>& out, float start, const Mode& mode, float phase)
{
    if (mode.gain == 0.0f || mode.hertz <= 0.0f || mode.hertz > 0.45f * kSampleRateF)
        return;
    const std::size_t first = samplesIn(start);
    const float turn = kTau * mode.hertz / kSampleRateF;
    const float decay = perSampleDecay(mode.seconds);
    const float attack = std::max(kSoftestAttack, 0.12f / mode.hertz) * kSampleRateF;
    const float twist = 2.0f * std::cos(turn);
    float now = std::sin(phase);
    float before = std::sin(phase - turn);
    float level = mode.gain;
    for (std::size_t i = first; i < out.size() && std::abs(level) > 0.00005f; ++i, level *= decay) {
        const float age = static_cast<float>(i - first);
        out[i] += level * now * (age < attack ? smoothRise(age / attack) : 1.0f);
        const float after = twist * now - before;
        before = now;
        now = after;
    }
}

void addBubble(std::vector<float>& out, float start, float hertz, float gain)
{
    const float radius = 3.0f / hertz;
    const float damping = kBubbleDamping * (0.13f / radius + 0.0072f / (radius * std::sqrt(radius)));
    const float decay = std::exp(-damping / kSampleRateF);
    const float rise = 0.10f * damping;
    const std::size_t first = samplesIn(start);
    float phase = 0.0f;
    float level = gain;
    for (std::size_t i = first; i < out.size() && level > 0.0001f; ++i, level *= decay) {
        const float t = static_cast<float>(i - first) / kSampleRateF;
        phase += kTau * hertz * (1.0f + rise * t) / kSampleRateF;
        out[i] += level * std::sin(phase) * smoothRise(t / 0.0012f);
    }
}

void addStrike(std::vector<float>& out, const ImpactRecipe& recipe, const Strike& strike, Random& random)
{
    const float weight = strike.weight;
    const Mode& thud = recipe.thud;
    const float thudHertz = random.vary(thud.hertz, 0.06f) * std::sqrt(strike.pitch);
    addMode(out, strike.start, { thudHertz, thud.seconds, thud.gain * strike.thud * weight });
    addMode(out, strike.start, { thudHertz * 1.72f, thud.seconds * 0.55f, 0.45f * thud.gain * strike.thud * weight });

    for (const Mode& mode : recipe.modes) {
        if (mode.gain <= 0.0f)
            continue;
        const float phase = kTau * random.unit();
        const Mode struck{ random.vary(mode.hertz, strike.detune) * strike.pitch, mode.seconds * strike.ring / std::sqrt(strike.pitch),
                           random.vary(mode.gain, 0.35f) * weight };
        addMode(out, strike.start + 0.0006f * random.unit(), struck, phase);
    }
    if (recipe.click > 0.0f)
        addClick(out, strike.start, recipe.clickHertz * strike.pitch, recipe.click * weight * 2.4f, random);
    addHiss(out, recipe.hiss, strike, random);

    const Grains& grains = recipe.grains;
    const int count = static_cast<int>(grains.perStrike * strike.grains);
    for (int i = 0; i < count; ++i) {
        const float position = std::pow(random.unit(), 1.5f);
        const float when = strike.start + grains.spread * strike.spread * position;
        const float hertz = random.pitchBetween(grains.lowHertz, grains.highHertz) * strike.pitch;
        const float fade = 1.0f - 0.75f * position;
        const float phase = kTau * random.unit();
        const Mode grain{ hertz, random.pitchBetween(grains.shortest, grains.longest) * strike.ring,
                          grains.gain * grainAmplitude(random) * fade * weight };
        addMode(out, when, grain, phase);
    }
}

void fadeEdges(std::vector<float>& samples, float fadeIn, float fadeOut)
{
    const std::size_t in = std::min(samplesIn(fadeIn), samples.size());
    const std::size_t out = std::min(samplesIn(fadeOut), samples.size());
    for (std::size_t i = 0; i < in; ++i)
        samples[i] *= smoothRise(static_cast<float>(i) / static_cast<float>(in));
    for (std::size_t i = 0; i < out; ++i)
        samples[samples.size() - 1 - i] *= smoothRise(static_cast<float>(i) / static_cast<float>(out));
}

void removeRumble(std::vector<float>& samples, float hertz)
{
    OnePole first;
    OnePole second;
    first.setCutoff(hertz);
    second.setCutoff(hertz);
    for (float& sample : samples)
        sample = second.high(first.high(sample));
}

float loudness(const std::vector<float>& samples)
{
    OnePole bass;
    bass.setCutoff(180.0f);
    const std::size_t window = samplesIn(kLoudnessWindow);
    double loudest = 0.0;
    double sum = 0.0;
    std::vector<float> weighted(samples.size());
    for (std::size_t i = 0; i < samples.size(); ++i) {
        weighted[i] = samples[i] - 0.7f * bass.low(samples[i]);
        sum += static_cast<double>(weighted[i]) * static_cast<double>(weighted[i]);
        if (i >= window)
            sum -= static_cast<double>(weighted[i - window]) * static_cast<double>(weighted[i - window]);
        loudest = std::max(loudest, sum);
    }
    return static_cast<float>(std::sqrt(loudest / static_cast<double>(window)));
}

void softenPeaks(std::vector<float>& samples, float highestPeak)
{
    const float knee = 0.5f * highestPeak;
    for (float& sample : samples) {
        const float size = std::abs(sample);
        if (size > knee)
            sample = std::copysign(knee + (highestPeak - knee) * std::tanh((size - knee) / (highestPeak - knee)), sample);
    }
}

void levelTo(std::vector<float>& samples, float wantedLoudness, float highestPeak)
{
    for (int pass = 0; pass < 3; ++pass) {
        const float level = loudness(samples);
        if (level <= 0.0f)
            return;
        for (float& sample : samples)
            sample *= wantedLoudness / level;
        softenPeaks(samples, highestPeak);
    }
}
}
