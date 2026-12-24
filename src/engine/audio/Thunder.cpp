#include "Thunder.hpp"

#include "Impact.hpp"

#include <array>
#include <span>
#include <utility>

namespace Engine::Audio {
namespace {
constexpr float kSoundSpeed = 343.0f;
constexpr float kLeadSeconds = 0.02f;

struct Point {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Channel {
    float distance = 1000.0f;
    float cloudBase = 1900.0f;
    float inCloud = 2600.0f;
    int branches = 7;
    int strokes = 3;
    float pulse = 0.006f;
    float bend = 1.0f;
};

float bell(Random& random) noexcept
{
    return random.noise() + random.noise() + random.noise();
}

class Path {
   public:
    Path(Point start, Point towards, float bend) : at(start), aim(towards), bend(bend) {}

    Point step(float length, Random& random) noexcept
    {
        travelled += length;
        if (travelled > nextWide) {
            nextWide = travelled + random.between(70.0f, 210.0f);
            wide = { 0.42f * bell(random), 0.30f * bell(random), 0.42f * bell(random) };
        }
        if (travelled > nextKink) {
            nextKink = travelled + random.between(9.0f, 34.0f);
            kink = { 0.38f * bell(random), 0.22f * bell(random), 0.38f * bell(random) };
        }
        Point way{ aim.x + bend * (wide.x + kink.x + 0.20f * bell(random)), aim.y + bend * (wide.y + kink.y + 0.12f * bell(random)),
                   aim.z + bend * (wide.z + kink.z + 0.20f * bell(random)) };
        const float size = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z) + 1.0e-4f;
        way = { way.x / size, way.y / size, way.z / size };
        at = { at.x + length * way.x, at.y + length * way.y, at.z + length * way.z };
        return way;
    }

    void turn(Point towards) noexcept { aim = towards; }
    const Point& position() const noexcept { return at; }

   private:
    Point at;
    Point aim;
    Point wide;
    Point kink;
    float bend;
    float travelled = 0.0f;
    float nextWide = 0.0f;
    float nextKink = 0.0f;
};

void addWave(std::vector<float>& out, float start, float seconds, float rise, float strength)
{
    if (start < 0.0f)
        return;
    const std::size_t first = samplesIn(start);
    const std::size_t count = std::max<std::size_t>(samplesIn(seconds), 6);
    const float edge = std::clamp(seconds / std::max(rise, 1.0e-5f), 2.0f, 30.0f);
    for (std::size_t i = 0; i < count && first + i < out.size(); ++i) {
        const float phase = (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
        out[first + i] += strength * std::min({ 1.0f, edge * phase, edge * (1.0f - phase) }) * (1.0f - 2.0f * phase);
    }
}

void addPath(std::vector<float>& out,
             Path& path,
             const Channel& channel,
             std::span<const float> strokes,
             float length,
             float strength,
             float fade,
             Random& random)
{
    float along = 0.0f;
    while (along < length) {
        const float piece = std::min(1.4f - 3.6f * std::log(std::max(random.unit(), 0.01f)), 22.0f);
        const Point way = path.step(piece, random);
        along += piece;
        const Point& at = path.position();
        const float range = std::sqrt(at.x * at.x + at.y * at.y + at.z * at.z) + 1.0f;
        const float facing = std::abs(way.x * at.x + way.y * at.y + way.z * at.z) / range;
        const float beam = 0.10f + 0.90f * std::pow(1.0f - std::min(facing, 1.0f), 1.3f);
        const float dimming = 1.0f - fade * along / length;
        const float size = strength * dimming * beam * piece / 5.0f * std::pow(channel.distance / range, 0.85f);
        const float stretched = channel.pulse * std::pow(range / 1000.0f + 0.3f, 0.25f);
        const float rise = 0.00004f + 0.0000011f * range;
        const float arrival = kLeadSeconds + (range - channel.distance) / kSoundSpeed;
        for (std::size_t stroke = 0; stroke < strokes.size(); ++stroke) {
            const float weight = stroke == 0 ? 1.0f : 0.55f / static_cast<float>(stroke);
            const float loud = random.between(0.25f, 1.0f);
            const float wide = random.pitchBetween(0.45f, 2.1f);
            const float late = 0.004f * random.unit();
            addWave(out, arrival + strokes[stroke] + late, stretched * wide, rise, size * weight * loud);
        }
    }
}

std::vector<float> channelSound(const Channel& channel, float seconds, Random& random)
{
    std::vector<float> out(samplesIn(seconds), 0.0f);
    std::vector<float> strokes{ 0.0f };
    for (int i = 1; i < channel.strokes; ++i)
        strokes.push_back(strokes.back() + random.between(0.045f, 0.130f));

    Path trunk({ channel.distance, 0.0f, 0.0f }, { 0.12f * random.noise(), 1.0f, 0.30f * random.noise() }, channel.bend);
    constexpr int kStretches = 8;
    for (int stretch = 0; stretch < kStretches; ++stretch) {
        addPath(out, trunk, channel, strokes, channel.cloudBase / kStretches, 1.0f, 0.0f, random);
        if (stretch < channel.branches) {
            const float angle = kTau * random.unit();
            Path branch(trunk.position(), { std::cos(angle), random.between(-0.8f, 0.3f), std::sin(angle) }, 1.2f * channel.bend);
            const float strength = random.between(0.25f, 0.6f);
            const float reach = random.between(120.0f, 700.0f);
            addPath(out, branch, channel, std::span(strokes).first(1), reach, strength, 0.85f, random);
        }
    }
    for (int arm = 0; arm < 2; ++arm) {
        const float angle = kTau * random.unit();
        Path across(trunk.position(), { std::cos(angle), random.between(-0.05f, 0.25f), std::sin(angle) }, 1.3f * channel.bend);
        addPath(out, across, channel, strokes, channel.inCloud * random.between(0.55f, 1.0f), 0.85f, 0.35f, random);
    }
    return out;
}

class Valley {
   public:
    Valley(float seconds, float dullHertz, Random& random)
    {
        constexpr std::array<float, kLines> kLengths{ 0.0413f, 0.0567f, 0.0719f, 0.0883f, 0.1049f, 0.1277f, 0.1511f, 0.1783f };
        for (std::size_t i = 0; i < kLines; ++i) {
            const float length = random.vary(kLengths[i], 0.06f);
            lines[i].samples.assign(samplesIn(length), 0.0f);
            lines[i].feedback = std::exp(-6.9078f * length / seconds);
            lines[i].tone.setCutoff(dullHertz * random.between(0.8f, 1.3f));
        }
        constexpr std::array<float, kSpreaders> kSpread{ 0.0053f, 0.0089f, 0.0147f, 0.0231f };
        for (std::size_t i = 0; i < kSpreaders; ++i)
            spreaders[i].assign(samplesIn(random.vary(kSpread[i], 0.08f)), 0.0f);
    }

    float next(float input) noexcept
    {
        for (std::size_t i = 0; i < kSpreaders; ++i) {
            std::vector<float>& memory = spreaders[i];
            float& held = memory[clock % memory.size()];
            const float passed = held - 0.62f * input;
            held = input + 0.62f * passed;
            input = passed;
        }
        std::array<float, kLines> heard;
        float sum = 0.0f;
        for (std::size_t i = 0; i < kLines; ++i) {
            heard[i] = lines[i].samples[clock % lines[i].samples.size()];
            sum += heard[i];
        }
        float out = 0.0f;
        for (std::size_t i = 0; i < kLines; ++i) {
            Line& line = lines[i];
            line.samples[clock % line.samples.size()] = input + line.feedback * line.tone.low(heard[i] - 0.25f * sum);
            out += i % 2 == 0 ? heard[i] : -heard[i];
        }
        ++clock;
        return 0.35f * out;
    }

   private:
    static constexpr std::size_t kLines = 8;
    static constexpr std::size_t kSpreaders = 4;
    struct Line {
        std::vector<float> samples;
        float feedback = 0.0f;
        OnePole tone;
    };
    std::array<Line, kLines> lines;
    std::array<std::vector<float>, kSpreaders> spreaders;
    std::size_t clock = 0;
};

struct Rolling {
    float floor = 0.2f;
    float rise = 0.05f;
    float fall = 0.5f;
    float gap = 0.9f;
    float dying = 5.0f;
};

struct Air {
    float valley = 1.0f;
    float valleySeconds = 3.0f;
    float valleyHertz = 700.0f;
    float body = 1.0f;
    float bodyHertz = 85.0f;
    float brightHertz = 6000.0f;
    float warmth = 1.6f;
    float lift = 0.4f;
    Rolling rolling;
};

float loudestIn(std::span<const float> samples) noexcept
{
    float loudest = 1.0e-6f;
    for (const float sample : samples)
        loudest = std::max(loudest, std::abs(sample));
    return loudest;
}

std::vector<float> peals(std::size_t count, const Rolling& rolling, Random& random)
{
    std::vector<float> envelope(count, rolling.floor);
    float start = 0.0f;
    float weight = 1.0f;
    const float seconds = static_cast<float>(count) / kSampleRateF;
    while (start < seconds) {
        const float rise = random.vary(rolling.rise, 0.45f);
        const float fall = perSampleDecay(5.0f * random.vary(rolling.fall, 0.40f));
        const std::size_t first = samplesIn(start);
        const std::size_t top = first + samplesIn(rise);
        float level = weight;
        for (std::size_t i = first; i < count && level > 0.002f; ++i) {
            if (i < top) {
                const float share = static_cast<float>(i - first) / static_cast<float>(top - first);
                envelope[i] += weight * share * share * (3.0f - 2.0f * share);
            } else {
                envelope[i] += level;
                level *= fall;
            }
        }
        start += rolling.gap * random.pitchBetween(0.45f, 1.9f);
        weight = random.between(0.30f, 1.0f) * std::exp(-start / rolling.dying);
    }
    return envelope;
}

void liftTail(std::vector<float>& samples, float share)
{
    const float peak = loudestIn(samples);
    const float rise = 1.0f - std::exp(-1.0f / (0.080f * kSampleRateF));
    const float fall = 1.0f - std::exp(-1.0f / (0.700f * kSampleRateF));
    float envelope = 0.3f;
    for (float& sample : samples) {
        const float size = std::abs(sample) / peak;
        envelope += (size - envelope) * (size > envelope ? rise : fall);
        sample *= std::pow(envelope + 0.01f, -share);
    }
}

std::vector<float> throughAir(std::vector<float> dry, const Air& air, Random& random)
{
    liftTail(dry, air.lift);
    const float scale = 1.0f / loudestIn(dry);
    Valley valley(air.valleySeconds, air.valleyHertz, random);
    StateFilter deep;
    StateFilter chest;
    OnePole grit;
    deep.set(air.bodyHertz, 0.7f);
    chest.set(2.3f * air.bodyHertz, 0.7f);
    grit.setCutoff(900.0f);
    const float rise = 1.0f - std::exp(-1.0f / (0.012f * kSampleRateF));
    const float fall = 1.0f - std::exp(-1.0f / (0.220f * kSampleRateF));
    const std::vector<float> rolling = peals(dry.size(), air.rolling, random);
    float swell = 0.0f;
    for (std::size_t i = 0; i < dry.size(); ++i) {
        const float direct = scale * dry[i];
        const float heard = direct + air.valley * valley.next(rolling[i] * direct);
        const float size = std::abs(heard);
        swell += (size - swell) * (size > swell ? rise : fall);
        const float noise = grit.low(random.noise());
        const float body = swell * (3.4f * deep.band(noise) + 2.0f * chest.band(noise));
        dry[i] = rolling[i] * (heard + air.body * body);
    }
    const float drive = air.warmth / loudestIn(dry);
    OnePole bright;
    OnePole brighter;
    bright.setCutoff(air.brightHertz);
    brighter.setCutoff(1.7f * air.brightHertz);
    for (float& sample : dry)
        sample = brighter.low(bright.low(std::tanh(drive * sample)));
    return dry;
}

void addTearing(std::vector<float>& out, float start, float seconds, float gain, Random& random)
{
    OnePole floor;
    floor.setCutoff(700.0f);
    std::vector<float> snaps(out.size(), 0.0f);
    float t = 0.0f;
    while (t < seconds) {
        const float progress = t / seconds;
        const float rate = 180.0f + 3600.0f * progress * progress;
        t += -std::log(std::max(random.unit(), 0.001f)) / rate;
        const float pick = random.unit();
        const float side = random.unit() < 0.5f ? -1.0f : 1.0f;
        const float width = random.pitchBetween(0.00012f, 0.0011f);
        addWave(snaps, start + t, width, 0.00003f, gain * (0.15f + 0.85f * progress) * (0.15f + 0.85f * pick * pick) * side);
    }
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] += floor.high(snaps[i]);
}

void addClap(std::vector<float>& out, float start, float strength, Random& random)
{
    addWave(out, start, random.between(0.0075f, 0.0110f), 0.00005f, 1.5f * strength);
    addWave(out, start + 0.0012f, random.between(0.0028f, 0.0045f), 0.00004f, 0.9f * strength);
    StateFilter filter;
    const std::size_t first = samplesIn(start);
    const float fall = perSampleDecay(0.42f);
    const float darken = perSampleDecay(0.30f);
    float level = 0.95f * strength;
    float brightness = 1.0f;
    for (std::size_t i = first; i < out.size() && level > 0.0004f; ++i) {
        if ((i - first) % 16 == 0)
            filter.set(260.0f + 9000.0f * brightness, 0.6f);
        out[i] += level * filter.low(random.noise());
        level *= fall;
        brightness *= darken;
    }
}

Clip settle(std::vector<float> samples, float wantedLoudness)
{
    removeRumble(samples, 24.0f);
    const float peak = loudestIn(samples);
    std::size_t used = samples.size();
    while (used > samplesIn(1.0f) && std::abs(samples[used - 1]) < 0.004f * peak)
        --used;
    samples.resize(used);
    for (float& sample : samples)
        sample /= peak;
    fadeEdges(samples, 0.0002f, 1.6f);
    levelTo(samples, wantedLoudness, 0.92f);
    return { std::move(samples), 1 };
}
}

Clip makeThunderCrack(std::uint32_t seed)
{
    Random random(seed * 2741u + 101u);
    constexpr float kSeconds = 7.5f;
    std::vector<float> out = channelSound(
        { .distance = 90.0f, .cloudBase = 1300.0f, .inCloud = 700.0f, .branches = 8, .strokes = 3, .pulse = 0.0050f }, kSeconds, random);
    const float scale = 0.55f / loudestIn(out);
    for (float& sample : out)
        sample *= scale;
    const float tear = random.between(0.09f, 0.17f);
    std::vector<float> close(out.size(), 0.0f);
    const std::size_t shift = samplesIn(tear);
    for (std::size_t i = shift; i < out.size(); ++i)
        close[i] = out[i - shift];
    addTearing(close, 0.004f, tear, 0.75f, random);
    addClap(close, tear, 1.0f, random);
    float t = tear;
    for (int i = 0; i < 5; ++i) {
        t += random.between(0.035f, 0.150f);
        addClap(close, t, random.between(0.22f, 0.62f), random);
    }
    addTearing(close, tear + 0.05f, random.between(0.35f, 0.65f), 0.20f, random);
    return settle(throughAir(std::move(close),
                             { .valley = 0.75f,
                               .valleySeconds = 3.4f,
                               .valleyHertz = 1100.0f,
                               .body = 0.95f,
                               .bodyHertz = 72.0f,
                               .brightHertz = 11000.0f,
                               .warmth = 2.2f,
                               .lift = 0.25f,
                               .rolling = { .floor = 0.14f, .rise = 0.004f, .fall = 0.46f, .gap = 0.95f, .dying = 4.5f } },
                             random),
                  0.40f);
}

Clip makeThunderRoll(std::uint32_t seed)
{
    Random random(seed * 3181u + 211u);
    return settle(throughAir(channelSound({ .distance = 700.0f,
                                            .cloudBase = 2100.0f,
                                            .inCloud = 3000.0f,
                                            .branches = 6,
                                            .strokes = 3,
                                            .pulse = 0.0085f,
                                            .bend = 1.15f },
                                          14.0f, random),
                             { .valley = 1.3f,
                               .valleySeconds = 4.2f,
                               .valleyHertz = 520.0f,
                               .body = 1.35f,
                               .bodyHertz = 68.0f,
                               .brightHertz = 1500.0f,
                               .warmth = 1.9f,
                               .lift = 0.55f,
                               .rolling = { .floor = 0.16f, .rise = 0.080f, .fall = 0.85f, .gap = 1.35f, .dying = 8.0f } },
                             random),
                  0.30f);
}

Clip makeThunderRumble(std::uint32_t seed)
{
    Random random(seed * 3907u + 307u);
    return settle(throughAir(channelSound({ .distance = 2600.0f,
                                            .cloudBase = 2400.0f,
                                            .inCloud = 4600.0f,
                                            .branches = 4,
                                            .strokes = 2,
                                            .pulse = 0.0125f,
                                            .bend = 1.35f },
                                          17.0f, random),
                             { .valley = 1.8f,
                               .valleySeconds = 5.2f,
                               .valleyHertz = 260.0f,
                               .body = 1.7f,
                               .bodyHertz = 58.0f,
                               .brightHertz = 420.0f,
                               .warmth = 1.7f,
                               .lift = 0.6f,
                               .rolling = { .floor = 0.22f, .rise = 0.420f, .fall = 1.30f, .gap = 2.00f, .dying = 11.0f } },
                             random),
                  0.24f);
}
}
