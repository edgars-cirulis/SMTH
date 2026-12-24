#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

namespace Engine::Audio {
inline constexpr int kSampleRate = 48000;
inline constexpr float kSampleRateF = static_cast<float>(kSampleRate);
inline constexpr float kTau = 2.0f * std::numbers::pi_v<float>;

inline std::size_t samplesIn(float seconds) noexcept
{
    return static_cast<std::size_t>(std::max(seconds, 0.0f) * kSampleRateF);
}

inline float decibels(float db) noexcept
{
    return std::pow(10.0f, db / 20.0f);
}

inline float perSampleDecay(float secondsToSilence) noexcept
{
    return std::exp(-6.9078f / (std::max(secondsToSilence, 0.0002f) * kSampleRateF));
}

class Random {
   public:
    explicit Random(std::uint32_t seed) noexcept : state(seed * 0x9e3779b9u ^ 0x5bd1e995u)
    {
        if (state == 0)
            state = 1;
        for (int i = 0; i < 4; ++i)
            next();
    }

    std::uint32_t next() noexcept
    {
        state ^= state << 13u;
        state ^= state >> 17u;
        state ^= state << 5u;
        return state;
    }
    float unit() noexcept { return static_cast<float>(next() >> 8u) / 16777216.0f; }
    float noise() noexcept { return 2.0f * unit() - 1.0f; }
    float between(float low, float high) noexcept { return low + (high - low) * unit(); }
    float pitchBetween(float low, float high) noexcept { return low * std::pow(high / low, unit()); }
    float vary(float value, float share) noexcept { return value * (1.0f + share * noise()); }

   private:
    std::uint32_t state;
};

class OnePole {
   public:
    void setCutoff(float hertz) noexcept { amount = 1.0f - std::exp(-kTau * std::min(hertz, 0.49f * kSampleRateF) / kSampleRateF); }
    float low(float input) noexcept { return value += (input - value) * amount; }
    float high(float input) noexcept { return input - low(input); }

   private:
    float amount = 1.0f;
    float value = 0.0f;
};

class StateFilter {
   public:
    void set(float hertz, float resonance) noexcept
    {
        g = std::tan(0.5f * kTau * std::clamp(hertz, 10.0f, 0.45f * kSampleRateF) / kSampleRateF);
        k = 1.0f / std::max(resonance, 0.3f);
        scale = 1.0f / (1.0f + g * (g + k));
    }
    void process(float input) noexcept
    {
        const float v3 = input - second;
        bandOut = scale * (first + g * v3);
        lowOut = second + g * bandOut;
        first = 2.0f * bandOut - first;
        second = 2.0f * lowOut - second;
    }
    float low(float input) noexcept
    {
        process(input);
        return lowOut;
    }
    float band(float input) noexcept
    {
        process(input);
        return k * bandOut;
    }

   private:
    float g = 0.1f;
    float k = 1.0f;
    float scale = 1.0f;
    float first = 0.0f;
    float second = 0.0f;
    float bandOut = 0.0f;
    float lowOut = 0.0f;
};
}
