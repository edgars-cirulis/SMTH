#include "SoundSynth.hpp"

#include "Impact.hpp"

#include <array>

namespace Engine::Audio {
namespace {
constexpr float kPeak = 0.92f;
constexpr float kLoopFade = 0.75f;

float follow(float seconds) noexcept
{
    return 1.0f - std::exp(-1.0f / (seconds * kSampleRateF));
}

std::vector<float> silence(float seconds)
{
    return std::vector<float>(samplesIn(seconds), 0.0f);
}

Clip finish(std::vector<float> samples, float wantedLoudness, float fadeOut = 0.03f)
{
    removeRumble(samples, 28.0f);
    std::size_t used = samples.size();
    float peak = 0.0f;
    for (const float sample : samples)
        peak = std::max(peak, std::abs(sample));
    while (used > samplesIn(0.05f) && std::abs(samples[used - 1]) < 0.0015f * peak)
        --used;
    samples.resize(std::min(samples.size(), used + samplesIn(fadeOut)));
    fadeEdges(samples, 0.0002f, fadeOut);
    levelTo(samples, wantedLoudness, kPeak);
    return { std::move(samples), 1 };
}

void sustain(std::vector<float>& samples, float share)
{
    const float rise = follow(0.030f);
    const float fall = follow(0.450f);
    float envelope = 0.0f;
    for (float& sample : samples) {
        const float size = std::abs(sample);
        envelope += (size - envelope) * (size > envelope ? rise : fall);
        sample *= std::pow(envelope + 0.004f, -share);
    }
}

float stepLoudness(SoundMaterial material) noexcept
{
    switch (material) {
        case SoundMaterial::Grass:
        case SoundMaterial::Leaves:
        case SoundMaterial::Sand:
            return 0.070f;
        case SoundMaterial::Cloth:
            return 0.055f;
        case SoundMaterial::Soil:
        case SoundMaterial::Snow:
            return 0.080f;
        default:
            return 0.090f;
    }
}

void addSplashNoise(std::vector<float>& out, float start, float attack, float decay, float bright, float dull, float gain, Random& random)
{
    StateFilter filter;
    OnePole body;
    body.setCutoff(260.0f);
    const std::size_t first = samplesIn(start);
    const float fall = perSampleDecay(decay * 2.2f);
    const float darken = perSampleDecay(decay * 3.0f);
    float level = gain;
    float brightness = 1.0f;
    for (std::size_t i = first; i < out.size() && level > 0.0002f; ++i) {
        const float t = static_cast<float>(i - first) / kSampleRateF;
        if ((i - first) % 32 == 0)
            filter.set(dull + (bright - dull) * brightness, 0.8f);
        const float rise = t < attack ? t / attack : 1.0f;
        if (t >= attack)
            level *= fall;
        brightness *= darken;
        out[i] += level * rise * rise * body.high(filter.low(random.noise()));
    }
}

void addBubbles(std::vector<float>& out, int count, float start, float spread, float low, float high, float gain, Random& random)
{
    for (int i = 0; i < count; ++i) {
        const float position = random.unit();
        addBubble(out, start + spread * position * position, random.pitchBetween(low, high), gain * (0.2f + 0.8f * random.unit()));
    }
}

void addCreak(std::vector<float>& out, float start, float seconds, float slow, float fast, float gain, Random& random)
{
    constexpr std::array<Mode, 5> board{ { { 390.0f, 0.030f, 0.9f },
                                           { 760.0f, 0.022f, 1.0f },
                                           { 1330.0f, 0.016f, 0.8f },
                                           { 2180.0f, 0.011f, 0.5f },
                                           { 3150.0f, 0.007f, 0.25f } } };
    float t = 0.0f;
    while (t < seconds) {
        const float progress = t / seconds;
        const float swell = std::sin(0.5f * kTau * progress);
        for (const Mode& mode : board)
            addMode(out, start + t, { random.vary(mode.hertz, 0.015f), mode.seconds, gain * mode.gain * swell * random.vary(1.0f, 0.35f) },
                    0.25f * kTau);
        const float rate = slow + (fast - slow) * std::sin(0.45f * kTau * progress);
        t += random.vary(1.0f / std::max(rate, 20.0f), 0.16f);
    }
}

void addLatch(std::vector<float>& out, float start, float gain, Random& random)
{
    constexpr std::array<Mode, 4> latch{
        { { 1720.0f, 0.030f, 0.5f }, { 2860.0f, 0.026f, 0.5f }, { 4390.0f, 0.018f, 0.35f }, { 6120.0f, 0.010f, 0.2f } }
    };
    for (const float delay : { 0.0f, 0.026f })
        for (const Mode& mode : latch)
            addMode(out, start + delay, { random.vary(mode.hertz, 0.04f), mode.seconds, gain * mode.gain * (delay > 0.0f ? 0.6f : 1.0f) },
                    kTau * random.unit());
}

template <typename Fill>
Clip makeLoop(float seconds, float wantedLoudness, std::uint32_t seed, const Fill& fill)
{
    const std::size_t length = samplesIn(seconds);
    const std::size_t overlap = samplesIn(kLoopFade);
    Clip loop;
    loop.channels = 2;
    loop.samples.resize(2 * length);
    std::array<std::vector<float>, 2> sides;
    for (std::size_t side = 0; side < 2; ++side) {
        std::vector<float>& samples = sides[side];
        samples.assign(length + overlap, 0.0f);
        Random random(seed + 977u * static_cast<std::uint32_t>(side));
        fill(samples, random);
        for (std::size_t i = 0; i < overlap; ++i) {
            const float blend = 0.25f * kTau * (static_cast<float>(i) + 0.5f) / static_cast<float>(overlap);
            samples[i] = samples[i] * std::sin(blend) + samples[length + i] * std::cos(blend);
        }
        samples.resize(length);
    }
    double power = 0.0;
    for (const std::vector<float>& side : sides)
        for (const float sample : side)
            power += static_cast<double>(sample) * static_cast<double>(sample);
    const float gain = wantedLoudness / static_cast<float>(std::sqrt(std::max(power / static_cast<double>(2 * length), 1.0e-12)));
    for (std::size_t i = 0; i < length; ++i)
        for (std::size_t side = 0; side < 2; ++side)
            loop.samples[2 * i + side] = std::clamp(gain * sides[side][i], -0.98f, 0.98f);
    return loop;
}

class Drift {
   public:
    Drift(float hertz, std::uint32_t seed) noexcept : random(seed), rate(hertz / kSampleRateF) { reach(); }

    float next() noexcept
    {
        position += rate;
        if (position >= 1.0f) {
            position -= 1.0f;
            from = to;
            to = random.unit();
        }
        const float blend = position * position * (3.0f - 2.0f * position);
        return from + (to - from) * blend;
    }

   private:
    void reach() noexcept
    {
        from = random.unit();
        to = random.unit();
    }

    Random random;
    float rate;
    float position = 0.0f;
    float from = 0.0f;
    float to = 0.0f;
};
}

Clip makeStep(SoundMaterial material, std::uint32_t seed)
{
    Random random(seed * 131u + static_cast<std::uint32_t>(material) * 7919u + 1u);
    const ImpactRecipe& recipe = impactRecipe(material);
    std::vector<float> out = silence(0.9f);
    const float pitch = random.vary(1.0f, 0.07f);
    addStrike(out, recipe, { .start = 0.002f, .weight = 0.8f, .pitch = pitch, .thud = 1.0f, .grains = 0.7f, .spread = 0.9f }, random);
    addStrike(out, recipe,
              { .start = random.between(0.070f, 0.105f),
                .weight = random.between(0.38f, 0.55f),
                .pitch = pitch * random.between(1.05f, 1.20f),
                .thud = 0.55f,
                .grains = 0.6f,
                .spread = 1.1f },
              random);
    return finish(std::move(out), stepLoudness(material));
}

Clip makePlace(SoundMaterial material, std::uint32_t seed)
{
    Random random(seed * 257u + static_cast<std::uint32_t>(material) * 6029u + 2u);
    std::vector<float> out = silence(1.2f);
    const float pitch = random.vary(0.86f, 0.05f);
    addStrike(out, impactRecipe(material),
              { .start = 0.002f, .weight = 1.2f, .pitch = pitch, .thud = 1.9f, .grains = 0.8f, .spread = 0.8f, .ring = 1.15f }, random);
    addStrike(out, impactRecipe(material),
              { .start = random.between(0.030f, 0.045f), .weight = 0.35f, .pitch = pitch * 1.25f, .thud = 0.4f, .grains = 0.4f }, random);
    return finish(std::move(out), 1.9f * stepLoudness(material));
}

Clip makeBreak(SoundMaterial material, std::uint32_t seed)
{
    Random random(seed * 389u + static_cast<std::uint32_t>(material) * 4421u + 3u);
    const ImpactRecipe& recipe = impactRecipe(material);
    std::vector<float> out = silence(1.8f);
    const float pitch = random.vary(0.84f, 0.07f);
    addStrike(out, recipe,
              { .start = 0.002f, .weight = 1.3f, .pitch = pitch, .thud = 1.4f, .grains = 2.8f, .spread = 1.8f, .hiss = 1.9f, .ring = 1.2f },
              random);
    const int cracks = 2 + static_cast<int>(2.0f * random.unit());
    for (int i = 0; i < cracks; ++i)
        addStrike(out, recipe,
                  { .start = random.between(0.018f, 0.095f),
                    .weight = random.between(0.35f, 0.75f),
                    .pitch = pitch * random.between(1.0f, 1.35f),
                    .thud = 0.5f,
                    .grains = 0.8f },
                  random);
    const int pieces = static_cast<int>(recipe.debris * random.between(0.8f, 1.2f));
    for (int i = 0; i < pieces; ++i) {
        const float position = random.unit();
        addStrike(out, recipe,
                  { .start = 0.05f + recipe.debrisSpread * position * (0.5f + position),
                    .weight = (0.30f - 0.20f * position) * random.between(0.4f, 1.0f),
                    .pitch = recipe.debrisPitch * random.pitchBetween(0.75f, 1.45f),
                    .thud = 0.05f,
                    .grains = 0.12f,
                    .spread = 0.5f,
                    .hiss = 0.3f,
                    .ring = random.between(0.7f, 1.6f),
                    .detune = 0.28f },
                  random);
    }
    return finish(std::move(out), 2.4f * stepLoudness(material), 0.05f);
}

Clip makeDoorOpen(std::uint32_t seed)
{
    Random random(seed * 613u + 11u);
    std::vector<float> out = silence(1.2f);
    addLatch(out, 0.002f, 0.30f, random);
    addCreak(out, 0.06f, random.between(0.24f, 0.32f), 62.0f, 118.0f, 0.055f, random);
    addStrike(out, impactRecipe(SoundMaterial::Wood), { .start = 0.34f, .weight = 0.45f, .pitch = 0.80f, .thud = 1.3f }, random);
    return finish(std::move(out), 0.150f, 0.05f);
}

Clip makeDoorClose(std::uint32_t seed)
{
    Random random(seed * 733u + 13u);
    std::vector<float> out = silence(1.4f);
    addCreak(out, 0.002f, random.between(0.13f, 0.18f), 88.0f, 132.0f, 0.040f, random);
    addStrike(out, impactRecipe(SoundMaterial::Wood), { .start = 0.185f, .weight = 1.4f, .pitch = 0.72f, .thud = 2.2f, .ring = 1.3f },
              random);
    addStrike(out, impactRecipe(SoundMaterial::Wood), { .start = 0.225f, .weight = 0.4f, .pitch = 0.95f }, random);
    addLatch(out, 0.200f, 0.22f, random);
    return finish(std::move(out), 0.190f, 0.05f);
}

Clip makeSplash(float size, std::uint32_t seed)
{
    Random random(seed * 911u + 17u);
    std::vector<float> out = silence(0.8f + 1.2f * size);
    addMode(out, 0.002f, { 92.0f - 24.0f * size, 0.10f + 0.12f * size, 0.45f * size });
    addSplashNoise(out, 0.002f, 0.010f, 0.09f + 0.16f * size, 5200.0f, 900.0f, 0.55f, random);
    addSplashNoise(out, 0.07f + 0.05f * size, 0.050f, 0.14f + 0.22f * size, 6800.0f, 1500.0f, 0.26f, random);
    addBubbles(out, static_cast<int>(45.0f + 110.0f * size), 0.05f, 0.25f + 0.65f * size, 520.0f, 2600.0f, 0.10f, random);
    addBubbles(out, static_cast<int>(30.0f + 70.0f * size), 0.12f, 0.35f + 0.85f * size, 2000.0f, 6200.0f, 0.06f, random);
    return finish(std::move(out), 0.10f + 0.12f * size, 0.12f);
}

Clip makeSwimStroke(std::uint32_t seed)
{
    Random random(seed * 1069u + 19u);
    std::vector<float> out = silence(1.0f);
    addSplashNoise(out, 0.0f, 0.13f, 0.17f, 2300.0f, 600.0f, 0.42f, random);
    addBubbles(out, 60, 0.06f, 0.50f, 480.0f, 2200.0f, 0.045f, random);
    return finish(std::move(out), 0.070f, 0.12f);
}

Clip makeThunder(float distance, std::uint32_t seed)
{
    constexpr float kSoundSpeed = 343.0f;
    constexpr float kSegment = 5.0f;
    constexpr float kCloudBase = 2600.0f;
    constexpr int kSegments = static_cast<int>(kCloudBase / kSegment);
    Random random(seed * 1277u + 23u);

    std::vector<float> dry = silence((std::hypot(distance, kCloudBase) - distance) / kSoundSpeed + 3.0f);
    float x = distance;
    float z = 0.0f;
    float leanX = 0.0f;
    float leanZ = 0.0f;
    for (int i = 0; i < kSegments; ++i) {
        if (i % 6 == 0) {
            leanX = 0.72f * leanX + 0.85f * random.noise();
            leanZ = 0.72f * leanZ + 0.85f * random.noise();
        }
        const float stepX = leanX + 0.45f * random.noise();
        const float stepZ = leanZ + 0.45f * random.noise();
        const float length = std::sqrt(stepX * stepX + stepZ * stepZ + 1.0f);
        x += kSegment * stepX;
        z += kSegment * stepZ;
        const float height = kSegment * static_cast<float>(i);
        const float range = std::sqrt(x * x + z * z + height * height);
        const float delay = (range - distance) / kSoundSpeed + 0.25f;
        const float along = std::abs(stepX * x + stepZ * z + height) / (length * range);
        const float facing = 0.12f + 0.88f * std::pow(1.0f - std::min(along, 1.0f), 1.6f);
        const float width = (0.0022f + 0.0000085f * range) * random.between(0.7f, 1.5f);
        const float strength = facing * distance / range * random.between(0.5f, 1.0f);
        if (delay < 0.0f)
            continue;
        const std::size_t first = samplesIn(delay);
        const std::size_t count = std::max<std::size_t>(samplesIn(width), 8);
        for (std::size_t s = 0; s < count && first + s < dry.size(); ++s) {
            const float phase = static_cast<float>(s) / static_cast<float>(count);
            const float edge = std::min({ 1.0f, 26.0f * phase, 26.0f * (1.0f - phase) });
            dry[first + s] += strength * edge * (1.0f - 2.0f * phase);
        }
    }

    constexpr int kEchoes = 9;
    std::vector<float> out = dry;
    for (int echo = 0; echo < kEchoes; ++echo) {
        const std::size_t late = samplesIn(random.between(0.12f, 1.9f));
        const float gain = random.between(0.12f, 0.34f) * std::exp(-static_cast<float>(late) / (1.6f * kSampleRateF));
        OnePole dull;
        dull.setCutoff(random.between(180.0f, 700.0f));
        for (std::size_t i = late; i < out.size(); ++i)
            out[i] += gain * dull.low(dry[i - late]);
    }
    OnePole air;
    OnePole airAgain;
    const float cutoff = std::clamp(1.1e6f / (distance + 60.0f), 260.0f, 7000.0f);
    air.setCutoff(cutoff);
    airAgain.setCutoff(1.6f * cutoff);
    for (float& sample : out)
        sample = airAgain.low(air.low(sample));
    std::size_t begin = 0;
    float peak = 0.0f;
    for (const float sample : out)
        peak = std::max(peak, std::abs(sample));
    while (begin < out.size() && std::abs(out[begin]) < 0.02f * peak)
        ++begin;
    out.erase(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(begin));
    for (float& sample : out)
        sample /= std::max(peak, 1.0e-6f);
    sustain(out, 0.60f);
    softenPeaks(out, 1.0f);
    return finish(std::move(out), 0.42f, 1.2f);
}

Clip makeRainLoop(std::uint32_t seed)
{
    return makeLoop(9.0f, 0.11f, seed + 31u, [seed](std::vector<float>& out, Random& random) {
        OnePole bottom;
        OnePole top;
        OnePole body;
        OnePole floor;
        bottom.setCutoff(900.0f);
        top.setCutoff(6500.0f);
        body.setCutoff(1100.0f);
        floor.setCutoff(170.0f);
        Drift swell(0.7f, seed + 5u);
        for (float& sample : out) {
            const float white = random.noise();
            sample = (0.80f + 0.40f * swell.next()) * (0.30f * top.low(bottom.high(white)) + 0.13f * body.low(floor.high(white)));
        }
        const float seconds = static_cast<float>(out.size()) / kSampleRateF;
        const int drops = static_cast<int>(430.0f * seconds);
        for (int i = 0; i < drops; ++i) {
            const float pick = random.unit();
            addMode(out, seconds * random.unit(),
                    { random.pitchBetween(1700.0f, 7800.0f), random.between(0.002f, 0.007f), 0.05f + 0.50f * pick * pick * pick * pick },
                    kTau * random.unit());
        }
        const int plops = static_cast<int>(22.0f * seconds);
        for (int i = 0; i < plops; ++i)
            addBubble(out, seconds * random.unit(), random.pitchBetween(520.0f, 2300.0f), 0.10f * random.unit());
    });
}

Clip makeRoofRainLoop(std::uint32_t seed)
{
    return makeLoop(7.0f, 0.075f, seed + 37u, [](std::vector<float>& out, Random& random) {
        OnePole top;
        OnePole topAgain;
        top.setCutoff(520.0f);
        topAgain.setCutoff(900.0f);
        for (float& sample : out)
            sample = 0.24f * topAgain.low(top.low(random.noise()));
        const float seconds = static_cast<float>(out.size()) / kSampleRateF;
        const int drops = static_cast<int>(210.0f * seconds);
        for (int i = 0; i < drops; ++i) {
            const float pick = random.unit();
            addMode(out, seconds * random.unit(),
                    { random.pitchBetween(170.0f, 1150.0f), random.between(0.006f, 0.022f), 0.03f + 0.22f * pick * pick * pick },
                    kTau * random.unit());
        }
    });
}

Clip makeWindLoop(std::uint32_t seed)
{
    return makeLoop(17.0f, 0.11f, seed + 41u, [seed](std::vector<float>& out, Random& random) {
        StateFilter low;
        StateFilter whistle;
        OnePole rumble;
        OnePole soften;
        rumble.setCutoff(160.0f);
        soften.setCutoff(1500.0f);
        Drift gust(0.33f, seed + 7u);
        Drift turn(0.21f, seed + 9u);
        Drift flutter(2.6f, seed + 11u);
        float strength = 0.0f;
        for (std::size_t i = 0; i < out.size(); ++i) {
            const float push = gust.next();
            const float sway = turn.next();
            const float shake = flutter.next();
            strength = 0.30f + 0.70f * push * push + 0.12f * shake;
            if (i % 32 == 0) {
                low.set(190.0f + 260.0f * push + 60.0f * shake, 0.9f);
                whistle.set(480.0f + 620.0f * sway + 160.0f * push, 2.6f);
            }
            const float air = soften.low(random.noise());
            out[i] = strength * (1.0f * low.band(air) + 0.34f * strength * whistle.band(air) + 0.9f * rumble.low(air));
        }
    });
}

Clip makeUnderwaterLoop(std::uint32_t seed)
{
    return makeLoop(8.0f, 0.085f, seed + 43u, [seed](std::vector<float>& out, Random& random) {
        OnePole deep;
        OnePole deeper;
        deep.setCutoff(170.0f);
        deeper.setCutoff(260.0f);
        Drift surge(0.6f, seed + 13u);
        for (float& sample : out)
            sample = (0.55f + 0.75f * surge.next()) * 1.6f * deeper.low(deep.low(random.noise()));
        const float seconds = static_cast<float>(out.size()) / kSampleRateF;
        const int groups = static_cast<int>(1.4f * seconds);
        for (int i = 0; i < groups; ++i)
            addBubbles(out, 2 + static_cast<int>(5.0f * random.unit()), seconds * random.unit(), 0.30f, 260.0f, 820.0f, 0.045f, random);
    });
}
}
