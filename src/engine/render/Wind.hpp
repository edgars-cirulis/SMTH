#pragma once

#include <cstdint>

namespace Engine::Render {
inline constexpr float kStrongWindSpeed = 14.0f;

struct WindState {
    float directionX = 1.0f;
    float directionZ = 0.0f;
    float mean = 0.0f;
    float speed = 0.0f;
    float gust = 0.0f;

    float strength() const noexcept { return speed / kStrongWindSpeed; }
    float meanStrength() const noexcept { return mean / kStrongWindSpeed; }
};

WindState windAt(double seconds, std::uint32_t seed, float storm) noexcept;

const char* windSource(float directionX, float directionZ) noexcept;

const char* windDescription(float speed) noexcept;
}
