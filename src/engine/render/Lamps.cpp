#include "Lamps.hpp"

#include <algorithm>
#include <cmath>

namespace Engine::Render {
namespace {
constexpr glm::vec3 kTorchGlow{ 4.6f, 2.25f, 0.90f };
constexpr float kFixedFalloff = 1.0f;
constexpr float kCarriedFalloff = 0.16f;
constexpr float kCarriedStrength = 2.1f;
constexpr glm::vec3 kLanternGlow{ 4.2f, 2.35f, 1.05f };

float smoothFade(float from, float to, float value) noexcept
{
    const float t = std::clamp((value - from) / std::max(to - from, 1.0e-4f), 0.0f, 1.0f);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

float seedAt(const glm::vec3& position) noexcept
{
    const auto cell = [](float value) { return static_cast<std::uint32_t>(static_cast<int>(std::floor(value)) & 15); };
    std::uint32_t h = cell(position.x) * 0x8da6b343u ^ static_cast<std::uint32_t>(static_cast<int>(position.y)) * 0xd8163841u ^
                      cell(position.z) * 0xcb1ab31fu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    return static_cast<float>(h & 0xffffu) / 65536.0f;
}
}

float lampFlicker(float seed, float timeSeconds) noexcept
{
    const float phase = seed * 61.0f;
    const float slow = std::sin(timeSeconds * 2.3f + phase) * 0.5f + std::sin(timeSeconds * 3.7f + phase * 1.7f) * 0.5f;
    const float quick = std::sin(timeSeconds * 9.1f + phase * 2.3f) * std::sin(timeSeconds * 5.3f + phase * 0.7f);
    return 0.92f + 0.05f * slow + 0.05f * quick;
}

void LampSelection::add(const Lamp& lamp, const glm::vec3& eye)
{
    const float distance = glm::length(lamp.position - eye);
    if (distance < kFlameRange)
        nearest.push_back({ lamp, distance, seedAt(lamp.position) });
}

void LampSelection::finish(float timeSeconds)
{
    const std::size_t kept = std::min(nearest.size(), kMaxFlames);
    std::partial_sort(nearest.begin(), nearest.begin() + static_cast<std::ptrdiff_t>(kept), nearest.end(),
                      [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });
    nearest.resize(kept);

    lampSpots = {};
    lampGlow = {};
    lamps = 0;
    carriedLamp = false;
    const float reach = kept > kMaxLamps ? std::min(kLampRange, nearest[kMaxLamps].distance) : kLampRange;
    for (std::size_t i = 0; i < std::min(kept, kMaxLamps); ++i) {
        const Candidate& candidate = nearest[i];
        const float fade = smoothFade(0.7f * reach, reach, candidate.distance);
        if (fade <= 0.0f)
            break;
        const float strength = fade * (candidate.lamp.carried ? kCarriedStrength : 1.0f) *
                               (candidate.lamp.burning ? lampFlicker(candidate.seed, timeSeconds) : 1.0f);
        lampSpots[lamps] = glm::vec4(candidate.lamp.position, candidate.lamp.carried ? 0.0f : kLampLevel);
        carriedLamp |= candidate.lamp.carried;
        lampGlow[lamps] = glm::vec4((candidate.lamp.burning ? kTorchGlow : kLanternGlow) * strength,
                                    candidate.lamp.carried ? kCarriedFalloff : kFixedFalloff);
        ++lamps;
    }

    flameInstances.clear();
    for (std::size_t i = kept; i-- > 0;) {
        const Candidate& candidate = nearest[i];
        const float flicker = candidate.lamp.burning ? lampFlicker(candidate.seed, timeSeconds) : 0.9f;
        const Lamp& lamp = candidate.lamp;
        flameInstances.push_back({ lamp.carried ? glm::vec4(lamp.carriedFlame, lamp.carriedScale) : glm::vec4(lamp.position, 1.0f),
                                   glm::vec4(candidate.seed, flicker, candidate.lamp.burning ? 1.0f : 0.0f,
                                             smoothFade(0.6f * kFlameRange, kFlameRange, candidate.distance)) });
    }
}
}
