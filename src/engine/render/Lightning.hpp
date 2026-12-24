#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace Engine::Render {
inline constexpr float kStrikeSeconds = 1.6f;
inline constexpr std::size_t kStrikeSlots = 2;

struct Strike {
    bool active = false;
    double x = 0.0;
    double z = 0.0;
    float groundY = 0.0f;
    float age = 0.0f;
    float distance = 0.0f;
    std::uint32_t seed = 0;
    float flash = 0.0f;
    float bolt = 0.0f;
    float glow = 0.0f;
};

struct Observer {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

float strikeFlash(float age, std::uint32_t seed) noexcept;
float strikeBolt(float age, std::uint32_t seed) noexcept;
float strikeGlow(float age, std::uint32_t seed) noexcept;
float strikeReach(float distance) noexcept;

float strikeRate(float activity) noexcept;

class Lightning {
   public:
    explicit Lightning(std::uint32_t seed) noexcept : state(seed | 1u) {}

    void update(float seconds, float activity, const Observer& observer) noexcept;

    float flash() const noexcept { return combined; }
    const std::array<Strike, kStrikeSlots>& strikes() const noexcept { return slots; }
    std::uint32_t strikeCount() const noexcept { return total; }

   private:
    float random() noexcept;
    void spawn(const Observer& observer) noexcept;

    std::array<Strike, kStrikeSlots> slots{};
    std::uint32_t state;
    std::uint32_t total = 0;
    float combined = 0.0f;
};
}
