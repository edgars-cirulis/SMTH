#include "Lightning.hpp"

#include "WeatherMath.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Engine::Render {
namespace {
constexpr float kMinActivity = 0.12f;
constexpr float kRiseSeconds = 0.006f;

float pulse(float age, float delay, float amplitude, float decay) noexcept
{
    const float t = age - delay;
    if (t < 0.0f)
        return 0.0f;
    return amplitude * Detail::smoothstep(0.0f, kRiseSeconds, t) * std::exp(-std::max(t - kRiseSeconds, 0.0f) / decay);
}

struct Pulses {
    float first;
    float second;
    float third;
};

Pulses pulses(float age, std::uint32_t seed, float stretch) noexcept
{
    using Detail::unitHash;
    return { pulse(age, 0.0f, 1.0f, 0.045f * stretch),
             pulse(age, 0.10f + 0.08f * unitHash(seed, 1), 0.55f + 0.35f * unitHash(seed, 2), 0.070f * stretch),
             pulse(age, 0.28f + 0.14f * unitHash(seed, 3), 0.30f + 0.30f * unitHash(seed, 4), 0.100f * stretch) };
}
}

float strikeFlash(float age, std::uint32_t seed) noexcept
{
    const Pulses p = pulses(age, seed, 1.0f);
    const float afterglow = 0.28f * pulse(age, 0.0f, 1.0f, 0.35f);
    return std::clamp(std::max({ p.first, p.second, p.third }) + afterglow, 0.0f, 1.0f);
}

float strikeBolt(float age, std::uint32_t seed) noexcept
{
    const Pulses p = pulses(age, seed, 0.55f);
    return std::clamp(std::max({ p.first, 0.9f * p.second, 0.6f * p.third }), 0.0f, 1.0f);
}

float strikeGlow(float age, std::uint32_t seed) noexcept
{
    const Pulses p = pulses(age, seed, 1.6f);
    const float afterglow = 0.55f * pulse(age, 0.0f, 1.0f, 0.55f);
    return std::clamp(std::max({ p.first, p.second, p.third }) * 0.8f + afterglow, 0.0f, 1.0f);
}

float strikeReach(float distance) noexcept
{
    const float ratio = distance / 260.0f;
    return 0.22f + 0.78f / (1.0f + ratio * ratio);
}

float strikeRate(float activity) noexcept
{
    if (activity < kMinActivity)
        return 0.0f;
    const float level = std::min(activity, 1.0f);
    return 0.010f + 0.24f * level * level;
}

float Lightning::random() noexcept
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<float>(state & 0xffffffu) / 16777216.0f;
}

void Lightning::spawn(const Observer& observer) noexcept
{
    const float azimuth = random() * 2.0f * std::numbers::pi_v<float>;
    const float pick = random();
    const float spread = random();
    const float distance = pick < 0.15f ? 70.0f + 110.0f * spread : (pick < 0.70f ? 180.0f + 300.0f * spread : 480.0f + 700.0f * spread);

    std::size_t slot = 0;
    for (std::size_t i = 0; i < slots.size(); ++i) {
        if (!slots[i].active) {
            slot = i;
            break;
        }
        if (slots[i].age > slots[slot].age)
            slot = i;
    }

    Strike& strike = slots[slot];
    strike = Strike{};
    strike.active = true;
    strike.x = observer.x + static_cast<double>(std::cos(azimuth) * distance);
    strike.z = observer.z + static_cast<double>(std::sin(azimuth) * distance);
    strike.groundY = static_cast<float>(observer.y) - 1.6f;
    strike.distance = distance;
    strike.seed = static_cast<std::uint32_t>(random() * 16777216.0f) * 257u + 1u;
    ++total;
}

void Lightning::update(float seconds, float activity, const Observer& observer) noexcept
{
    seconds = std::clamp(seconds, 0.0f, 1.0f);
    for (Strike& strike : slots) {
        if (!strike.active)
            continue;
        strike.age += seconds;
        if (strike.age > kStrikeSeconds)
            strike = Strike{};
    }

    const float rate = strikeRate(activity);
    if (rate > 0.0f && random() < 1.0f - std::exp(-rate * seconds))
        spawn(observer);

    combined = 0.0f;
    for (Strike& strike : slots) {
        if (!strike.active)
            continue;
        strike.flash = strikeFlash(strike.age, strike.seed);
        strike.bolt = strikeBolt(strike.age, strike.seed);
        strike.glow = strikeGlow(strike.age, strike.seed);
        combined = std::max(combined, strike.flash * strikeReach(strike.distance));
    }
}
}
