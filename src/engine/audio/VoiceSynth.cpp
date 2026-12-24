#include "VoiceSynth.hpp"

#include "Impact.hpp"

#include <array>

namespace Engine::Audio {
namespace {
constexpr float kPeak = 0.92f;

struct Formant {
    float hertz = 500.0f;
    float sharpness = 6.0f;
    float gain = 1.0f;
};

struct VoiceShape {
    float seconds = 0.8f;
    std::array<float, 3> pitch{ 120.0f, 140.0f, 110.0f };
    std::array<Formant, 3> formants{};
    float opening = 1.0f;
    float breath = 0.1f;
    float rough = 0.1f;
    float vibratoHertz = 5.0f;
    float vibrato = 0.02f;
    float tremble = 0.0f;
    int bursts = 1;
    float gap = 0.05f;
    float attack = 0.05f;
    float loudness = 0.12f;
};

constexpr std::array<VoiceShape, kSpeakerCount> kShapes{ {
    { .seconds = 1.35f,
      .pitch = { 104, 148, 98 },
      .formants = { { { 330, 5, 1.0f }, { 820, 7, 0.5f }, { 2300, 8, 0.10f } } },
      .opening = 1.55f,
      .breath = 0.07f,
      .rough = 0.10f,
      .attack = 0.16f,
      .loudness = 0.14f },
    { .seconds = 0.17f,
      .pitch = { 92, 118, 84 },
      .formants = { { { 480, 4, 1.0f }, { 1250, 5, 0.7f }, { 2700, 5, 0.35f } } },
      .breath = 0.55f,
      .rough = 0.55f,
      .bursts = 3,
      .gap = 0.10f,
      .attack = 0.02f,
      .loudness = 0.12f },
    { .seconds = 0.85f,
      .pitch = { 300, 345, 285 },
      .formants = { { { 720, 5, 1.0f }, { 1550, 7, 0.7f }, { 2800, 7, 0.3f } } },
      .opening = 1.2f,
      .breath = 0.10f,
      .rough = 0.12f,
      .vibratoHertz = 9.0f,
      .vibrato = 0.035f,
      .tremble = 0.55f,
      .attack = 0.05f,
      .loudness = 0.11f },
    { .seconds = 0.085f,
      .pitch = { 640, 720, 470 },
      .formants = { { { 1150, 4, 1.0f }, { 2500, 6, 0.8f }, { 3700, 6, 0.3f } } },
      .breath = 0.20f,
      .rough = 0.25f,
      .bursts = 4,
      .gap = 0.09f,
      .attack = 0.008f,
      .loudness = 0.09f },
    { .seconds = 0.34f,
      .pitch = { 390, 430, 330 },
      .formants = { { { 800, 5, 1.0f }, { 1700, 6, 0.4f }, { 3000, 7, 0.12f } } },
      .breath = 0.15f,
      .rough = 0.10f,
      .attack = 0.04f,
      .loudness = 0.07f },
    { .seconds = 0.17f,
      .pitch = { 210, 290, 160 },
      .formants = { { { 620, 4, 1.0f }, { 1350, 5, 0.8f }, { 2700, 5, 0.35f } } },
      .breath = 0.35f,
      .rough = 0.45f,
      .bursts = 2,
      .gap = 0.16f,
      .attack = 0.012f,
      .loudness = 0.14f },
    { .seconds = 1.25f,
      .pitch = { 78, 104, 66 },
      .formants = { { { 430, 5, 1.0f }, { 930, 7, 0.65f }, { 2350, 7, 0.22f } } },
      .opening = 1.25f,
      .breath = 0.42f,
      .rough = 0.60f,
      .vibratoHertz = 3.4f,
      .vibrato = 0.05f,
      .attack = 0.14f,
      .loudness = 0.12f },
    {},
    { .seconds = 0.55f,
      .pitch = { 60, 80, 50 },
      .formants = { { { 2600, 3, 0.8f }, { 4300, 3, 1.0f }, { 6900, 3, 0.8f } } },
      .breath = 6.0f,
      .rough = 0.8f,
      .tremble = 0.8f,
      .attack = 0.05f,
      .loudness = 0.08f },
    { .seconds = 1.9f,
      .pitch = { 44, 62, 36 },
      .formants = { { { 170, 4, 1.0f }, { 410, 5, 0.9f }, { 1100, 6, 0.35f } } },
      .opening = 1.3f,
      .breath = 0.35f,
      .rough = 0.75f,
      .vibratoHertz = 2.2f,
      .vibrato = 0.05f,
      .attack = 0.22f,
      .loudness = 0.19f },
    { .seconds = 0.24f,
      .pitch = { 176, 168, 118 },
      .formants = { { { 640, 5, 1.0f }, { 1080, 7, 0.7f }, { 2450, 8, 0.25f } } },
      .breath = 0.22f,
      .rough = 0.18f,
      .attack = 0.012f,
      .loudness = 0.13f },
} };

VoiceShape moodOf(VoiceShape shape, Mood mood)
{
    const auto scalePitch = [&shape](float start, float middle, float end) {
        shape.pitch[0] *= start;
        shape.pitch[1] *= middle;
        shape.pitch[2] *= end;
    };
    switch (mood) {
        case Mood::Idle:
            break;
        case Mood::Hurt:
            shape.seconds = std::min(shape.seconds * 0.6f, 0.45f);
            shape.bursts = std::min(shape.bursts, 2);
            shape.attack = std::min(shape.attack, 0.02f);
            shape.rough += 0.15f;
            shape.loudness *= 1.15f;
            scalePitch(1.35f, 1.30f, 0.95f);
            break;
        case Mood::Death:
            shape.seconds = std::max(shape.seconds * 1.1f, 0.5f);
            shape.bursts = 1;
            shape.breath += 0.12f;
            scalePitch(1.25f, 0.95f, 0.50f);
            break;
        case Mood::Attack:
            shape.seconds = std::min(shape.seconds * 0.8f, 0.8f);
            shape.attack = std::min(shape.attack, 0.05f);
            shape.rough += 0.25f;
            shape.loudness *= 1.2f;
            scalePitch(1.05f, 1.25f, 1.0f);
            break;
    }
    return shape;
}

std::vector<float> silence(float seconds)
{
    return std::vector<float>(samplesIn(seconds), 0.0f);
}

Clip finish(std::vector<float> samples, float wantedLoudness, float fadeOut = 0.04f)
{
    removeRumble(samples, 28.0f);
    fadeEdges(samples, 0.001f, fadeOut);
    levelTo(samples, wantedLoudness, kPeak);
    return { std::move(samples), 1 };
}

float along(const std::array<float, 3>& values, float t)
{
    const float a = values[0] + (values[1] - values[0]) * t;
    const float b = values[1] + (values[2] - values[1]) * t;
    return a + (b - a) * t;
}

void addBurst(std::vector<float>& out, float start, const VoiceShape& shape, float pitchScale, Random& random)
{
    std::array<StateFilter, 3> resonators;
    OnePole tilt;
    tilt.setCutoff(3200.0f);
    const std::size_t first = samplesIn(start);
    const std::size_t count = std::min(samplesIn(shape.seconds), out.size() - std::min(first, out.size()));
    const float wander = random.between(0.0f, kTau);
    float phase = 0.0f;
    float jitter = 0.0f;
    float cycleGain = 1.0f;
    for (std::size_t i = 0; i < count; ++i) {
        const float seconds = static_cast<float>(i) / kSampleRateF;
        const float t = static_cast<float>(i) / static_cast<float>(count);
        const float bend = 1.0f + shape.vibrato * std::sin(kTau * shape.vibratoHertz * seconds + wander);
        const float hertz = along(shape.pitch, t) * pitchScale * bend * (1.0f + jitter);
        phase += hertz / kSampleRateF;
        if (phase >= 1.0f) {
            phase -= 1.0f;
            jitter = 0.10f * shape.rough * random.noise();
            cycleGain = 1.0f - 0.7f * shape.rough * random.unit();
        }
        const float open = phase < 0.62f ? std::sin(0.5f * kTau * phase / 0.62f) : 0.0f;
        const float pulse = (open * open - 0.31f) * cycleGain;
        const float air = shape.breath * random.noise() * (0.25f + 0.75f * open);
        const float source = tilt.low(pulse) * 1.6f + 0.4f * pulse + 0.35f * air;
        if (i % 32 == 0) {
            const float mouth = 1.0f + (shape.opening - 1.0f) * std::sin(0.5f * kTau * std::min(t * 1.1f, 1.0f));
            for (std::size_t f = 0; f < resonators.size(); ++f)
                resonators[f].set(shape.formants[f].hertz * (f == 2 ? 1.0f : mouth), shape.formants[f].sharpness);
        }
        float voiced = 0.12f * source;
        for (std::size_t f = 0; f < resonators.size(); ++f)
            voiced += shape.formants[f].gain * resonators[f].band(source);
        const float rise = std::min(1.0f, seconds / shape.attack);
        const float fall = std::min(1.0f, (1.0f - t) / 0.35f);
        const float shake = 1.0f - shape.tremble * (0.5f + 0.5f * std::sin(kTau * shape.vibratoHertz * 1.05f * seconds));
        out[first + i] += voiced * rise * rise * (3.0f - 2.0f * rise) * fall * shake;
    }
}

Clip makeRattle(Mood mood, std::uint32_t seed)
{
    Random random(seed * 1931u + 7u * static_cast<std::uint32_t>(mood) + 3u);
    const float length = mood == Mood::Death ? 0.9f : (mood == Mood::Hurt ? 0.22f : 0.5f);
    const int clicks = mood == Mood::Death ? 22 : (mood == Mood::Hurt ? 7 : 11);
    std::vector<float> out = silence(length + 0.25f);
    for (int i = 0; i < clicks; ++i) {
        const float at = length * std::pow(random.unit(), mood == Mood::Hurt ? 2.0f : 1.0f);
        const float hertz = random.pitchBetween(620.0f, 2100.0f);
        const float gain = random.between(0.3f, 1.0f);
        addMode(out, at, { hertz, random.between(0.018f, 0.05f), gain });
        addMode(out, at, { hertz * 2.63f, 0.014f, 0.45f * gain });
        addMode(out, at, { hertz * 0.41f, 0.03f, 0.35f * gain });
    }
    return finish(std::move(out), 0.10f);
}

void addNoise(std::vector<float>& out, float start, float attack, float decay, float lowHertz, float highHertz, float gain, Random& random)
{
    OnePole low;
    OnePole high;
    low.setCutoff(highHertz);
    high.setCutoff(lowHertz);
    const float fall = perSampleDecay(decay * 2.2f);
    float level = 1.0f;
    for (std::size_t i = samplesIn(start), n = 0; i < out.size(); ++i, ++n) {
        const float seconds = static_cast<float>(n) / kSampleRateF;
        const float rise = std::min(1.0f, seconds / std::max(attack, 1.0e-4f));
        if (seconds > attack)
            level *= fall;
        out[i] += gain * rise * level * high.high(low.low(random.noise()));
        if (level < 1.0e-4f)
            break;
    }
}

void addTone(std::vector<float>& out, float start, float seconds, float from, float to, float gain, float decay)
{
    const std::size_t first = samplesIn(start);
    const std::size_t count = samplesIn(seconds);
    float phase = 0.0f;
    const float fall = perSampleDecay(decay);
    float level = 1.0f;
    for (std::size_t i = 0; i < count && first + i < out.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(count);
        phase += from * std::pow(to / from, t) / kSampleRateF;
        phase -= std::floor(phase);
        const float rise = std::min(1.0f, static_cast<float>(i) / 90.0f);
        const float fade = std::min(1.0f, 6.0f * (1.0f - t));
        level *= fall;
        out[first + i] += gain * level * rise * fade * (std::sin(kTau * phase) + 0.18f * std::sin(2.0f * kTau * phase));
    }
}

void addBell(std::vector<float>& out, float start, float hertz, float gain, float seconds)
{
    constexpr std::array<Mode, 4> partials{
        { { 1.0f, 1.0f, 1.0f }, { 2.0f, 0.6f, 0.42f }, { 3.01f, 0.35f, 0.20f }, { 5.4f, 0.12f, 0.10f } }
    };
    for (const Mode& partial : partials)
        addMode(out, start, { hertz * partial.hertz, seconds * partial.seconds, gain * partial.gain });
}
}

Clip makeVoice(Speaker speaker, Mood mood, std::uint32_t seed)
{
    if (speaker == Speaker::Skeleton)
        return makeRattle(mood, seed);
    Random random(seed * 2971u + 131u * static_cast<std::uint32_t>(speaker) + 17u * static_cast<std::uint32_t>(mood) + 5u);
    const VoiceShape shape = moodOf(kShapes[static_cast<std::size_t>(speaker)], mood);
    std::vector<float> out = silence((shape.seconds + shape.gap) * static_cast<float>(shape.bursts) + 0.15f);
    const float key = random.vary(1.0f, 0.06f);
    float start = 0.002f;
    for (int i = 0; i < shape.bursts; ++i) {
        VoiceShape burst = shape;
        const bool last = i == shape.bursts - 1;
        burst.seconds *= random.vary(last && shape.bursts > 1 ? 1.35f : 1.0f, 0.12f);
        addBurst(out, start, burst, key * random.vary(last && shape.bursts > 1 ? 1.12f : 1.0f, 0.04f), random);
        start += burst.seconds + shape.gap * random.between(0.7f, 1.3f);
    }
    if (speaker == Speaker::Warden)
        addNoise(out, 0.05f, 0.3f, 0.8f, 40.0f, 260.0f, 0.25f, random);
    return finish(std::move(out), shape.loudness, 0.06f);
}

Clip makeBite(std::uint32_t seed)
{
    Random random(seed * 311u + 41u);
    std::vector<float> out = silence(0.24f);
    for (int i = 0; i < 9; ++i) {
        const float loud = random.between(0.3f, 0.9f);
        const float decay = random.between(0.006f, 0.02f);
        addNoise(out, random.between(0.0f, 0.10f), 0.001f, decay, 900.0f, 5200.0f, loud, random);
    }
    addMode(out, 0.004f, { random.between(190.0f, 240.0f), 0.035f, 0.35f });
    return finish(std::move(out), 0.085f, 0.03f);
}

Clip makePickup(std::uint32_t seed)
{
    std::vector<float> out = silence(0.13f);
    const float key = 1.0f + 0.08f * static_cast<float>(seed % 3);
    addTone(out, 0.001f, 0.075f, 340.0f * key, 920.0f * key, 0.8f, 0.14f);
    return finish(std::move(out), 0.055f, 0.02f);
}

Clip makeSparkle(std::uint32_t seed)
{
    std::vector<float> out = silence(0.42f);
    const float key = 1568.0f * (seed % 2 == 0 ? 1.0f : 1.122f);
    addBell(out, 0.001f, key, 0.5f, 0.22f);
    addBell(out, 0.055f, key * 1.498f, 0.35f, 0.24f);
    return finish(std::move(out), 0.045f, 0.05f);
}

Clip makeFanfare(bool grand, std::uint32_t seed)
{
    std::vector<float> out = silence(grand ? 1.9f : 1.2f);
    const float root = seed % 2 == 0 ? 523.25f : 587.33f;
    const std::array<float, 4> steps{ 1.0f, 1.2599f, 1.4983f, 2.0f };
    for (std::size_t i = 0; i < steps.size(); ++i) {
        const float at = static_cast<float>(i) * (grand ? 0.11f : 0.075f);
        addBell(out, at, root * steps[i], 0.5f, grand ? 1.1f : 0.6f);
        if (grand)
            addBell(out, at + 0.004f, root * steps[i] * 0.5f, 0.4f, 1.2f);
    }
    return finish(std::move(out), 0.09f, 0.2f);
}

Clip makeBowShot(std::uint32_t seed)
{
    Random random(seed * 421u + 9u);
    std::vector<float> out = silence(0.42f);
    addMode(out, 0.001f, { random.between(150.0f, 172.0f), 0.13f, 0.7f });
    addMode(out, 0.001f, { random.between(310.0f, 345.0f), 0.09f, 0.4f });
    addNoise(out, 0.004f, 0.02f, 0.09f, 700.0f, 5200.0f, 0.35f, random);
    return finish(std::move(out), 0.10f, 0.05f);
}

Clip makeArrowHit(std::uint32_t seed)
{
    Random random(seed * 577u + 3u);
    std::vector<float> out = silence(0.3f);
    addStrike(out, impactRecipe(SoundMaterial::Wood), { .start = 0.001f, .weight = 0.6f, .pitch = 1.5f, .thud = 0.7f }, random);
    addMode(out, 0.006f, { random.between(96.0f, 120.0f), 0.10f, 0.12f });
    return finish(std::move(out), 0.10f, 0.05f);
}

Clip makeToolBreak(std::uint32_t seed)
{
    Random random(seed * 761u + 29u);
    std::vector<float> out = silence(0.7f);
    addStrike(out, impactRecipe(SoundMaterial::Metal), { .start = 0.001f, .weight = 1.0f, .pitch = 1.2f }, random);
    addStrike(out, impactRecipe(SoundMaterial::Wood), { .start = 0.02f, .weight = 1.2f, .pitch = 0.9f }, random);
    addStrike(out, impactRecipe(SoundMaterial::Metal), { .start = 0.12f, .weight = 0.5f, .pitch = 1.7f }, random);
    return finish(std::move(out), 0.14f, 0.08f);
}

Clip makeSlam(std::uint32_t seed)
{
    Random random(seed * 877u + 61u);
    std::vector<float> out = silence(1.4f);
    addTone(out, 0.001f, 0.5f, 92.0f, 34.0f, 1.2f, 0.55f);
    addNoise(out, 0.001f, 0.004f, 0.22f, 60.0f, 900.0f, 0.9f, random);
    for (int i = 0; i < 10; ++i)
        addStrike(out, impactRecipe(SoundMaterial::Stone),
                  { .start = random.between(0.02f, 0.5f), .weight = random.between(0.2f, 0.6f), .pitch = random.between(0.6f, 1.1f) },
                  random);
    return finish(std::move(out), 0.24f, 0.2f);
}

Clip makeWarp(std::uint32_t seed)
{
    Random random(seed * 991u + 13u);
    std::vector<float> out = silence(1.7f);
    for (int i = 0; i < 7; ++i) {
        const float at = 0.09f * static_cast<float>(i);
        addTone(out, at, 0.9f, 220.0f * (1.0f + 0.5f * static_cast<float>(i)), 440.0f * (1.0f + 0.5f * static_cast<float>(i)), 0.22f, 1.0f);
    }
    addNoise(out, 0.0f, 0.55f, 0.35f, 800.0f, 7000.0f, 0.16f, random);
    return finish(std::move(out), 0.10f, 0.3f);
}

Clip makeTick(std::uint32_t seed)
{
    Random random(seed * 67u + 5u);
    std::vector<float> out = silence(0.09f);
    addMode(out, 0.001f, { random.between(980.0f, 1060.0f), 0.022f, 0.6f });
    addMode(out, 0.001f, { random.between(2300.0f, 2500.0f), 0.010f, 0.3f });
    return finish(std::move(out), 0.045f, 0.02f);
}

Clip makePunch(std::uint32_t seed)
{
    Random random(seed * 199u + 21u);
    std::vector<float> out = silence(0.22f);
    addTone(out, 0.001f, 0.09f, random.between(170.0f, 200.0f), 70.0f, 0.9f, 0.10f);
    addNoise(out, 0.001f, 0.001f, 0.018f, 300.0f, 3800.0f, 0.8f, random);
    return finish(std::move(out), 0.13f, 0.03f);
}

Clip makeSwish(std::uint32_t seed)
{
    Random random(seed * 433u + 71u);
    std::vector<float> out = silence(0.34f);
    OnePole low;
    OnePole high;
    const float top = random.between(3200.0f, 4200.0f);
    const std::size_t count = samplesIn(0.24f);
    for (std::size_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(count);
        const float arc = std::sin(0.5f * kTau * std::pow(t, 0.72f));
        low.setCutoff(500.0f + top * arc);
        high.setCutoff(260.0f + 900.0f * arc);
        out[i] = arc * arc * high.high(low.low(random.noise()));
    }
    return finish(std::move(out), 0.050f, 0.04f);
}

Clip makeClang(std::uint32_t seed)
{
    Random random(seed * 547u + 83u);
    std::vector<float> out = silence(0.8f);
    addStrike(out, impactRecipe(SoundMaterial::Metal), { .start = 0.001f, .weight = 0.8f, .pitch = 0.82f }, random);
    addStrike(out, impactRecipe(SoundMaterial::Wood), { .start = 0.003f, .weight = 1.1f, .pitch = 0.7f, .thud = 1.2f }, random);
    return finish(std::move(out), 0.13f, 0.08f);
}

Clip makeParry(std::uint32_t seed)
{
    Random random(seed * 619u + 97u);
    std::vector<float> out = silence(1.5f);
    const float key = random.between(1240.0f, 1330.0f);
    constexpr std::array<Mode, 6> ring{ { { 1.0f, 0.9f, 0.7f },
                                          { 1.52f, 0.7f, 0.5f },
                                          { 2.31f, 0.5f, 0.42f },
                                          { 3.17f, 0.32f, 0.3f },
                                          { 4.4f, 0.2f, 0.2f },
                                          { 6.1f, 0.1f, 0.12f } } };
    for (const Mode& mode : ring) {
        addMode(out, 0.001f, { key * mode.hertz, mode.seconds, mode.gain });
        addMode(out, 0.002f, { key * mode.hertz * 1.004f, 0.9f * mode.seconds, 0.7f * mode.gain });
    }
    addNoise(out, 0.0f, 0.001f, 0.012f, 1800.0f, 9000.0f, 0.9f, random);
    return finish(std::move(out), 0.12f, 0.2f);
}

Clip makeBolt(std::uint32_t seed)
{
    Random random(seed * 701u + 11u);
    std::vector<float> out = silence(0.7f);
    const float key = random.vary(1.0f, 0.05f);
    addTone(out, 0.001f, 0.34f, 1180.0f * key, 240.0f * key, 0.6f, 0.30f);
    addTone(out, 0.004f, 0.30f, 1770.0f * key, 380.0f * key, 0.28f, 0.24f);
    addNoise(out, 0.0f, 0.012f, 0.12f, 900.0f, 6400.0f, 0.4f, random);
    return finish(std::move(out), 0.10f, 0.1f);
}

Clip makeRiftHum(std::uint32_t seed)
{
    Random random(seed * 787u + 19u);
    std::vector<float> out = silence(3.2f);
    const float key = random.between(52.0f, 58.0f);
    for (const float part : { 1.0f, 1.006f, 1.498f, 2.01f, 2.99f }) {
        const std::size_t count = out.size();
        float phase = random.unit();
        for (std::size_t i = 0; i < count; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(count);
            const float swell = std::sin(0.5f * kTau * t);
            phase += key * part * (1.0f + 0.012f * std::sin(kTau * 3.0f * t)) / kSampleRateF;
            phase -= std::floor(phase);
            out[i] += swell * swell * std::sin(kTau * phase) / part;
        }
    }
    addNoise(out, 0.2f, 1.1f, 0.7f, 200.0f, 1400.0f, 0.12f, random);
    return finish(std::move(out), 0.12f, 0.4f);
}

Clip makeChime(std::uint32_t seed)
{
    std::vector<float> out = silence(3.4f);
    const float root = seed % 2 == 0 ? 293.66f : 329.63f;
    constexpr std::array<float, 5> steps{ 1.0f, 1.4983f, 2.0f, 2.2449f, 2.9966f };
    for (std::size_t i = 0; i < steps.size(); ++i)
        addBell(out, 0.16f * static_cast<float>(i), root * steps[i], 0.5f - 0.05f * static_cast<float>(i), 2.2f);
    addTone(out, 0.0f, 2.6f, 0.5f * root, 0.5f * root, 0.30f, 2.2f);
    return finish(std::move(out), 0.09f, 0.4f);
}
}
