#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace Engine::Render::Detail {
inline float smoothstep(float edge0, float edge1, float x) noexcept
{
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline std::uint32_t hash32(std::uint32_t seed, std::uint32_t salt) noexcept
{
    std::uint32_t h = seed * 0x9e3779b1u + salt * 0x85ebca6bu;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return h;
}

inline float unitHash(std::uint32_t seed, std::uint32_t salt) noexcept
{
    return static_cast<float>(hash32(seed, salt) & 0xffffffu) / 16777216.0f;
}

inline float phase(std::uint32_t seed, std::uint32_t wave) noexcept
{
    return unitHash(seed, wave) * 2.0f * std::numbers::pi_v<float>;
}
}
