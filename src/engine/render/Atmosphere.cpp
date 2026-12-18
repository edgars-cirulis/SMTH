#include "Atmosphere.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Engine::Render {
namespace {

float smoothstep(float edge0, float edge1, float x)
{
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The light never gets lower than this, because shadows would stretch beyond
// the shadow maps. Its intensity is zero well before that.
constexpr float kMinLightElevation = 0.12f;
constexpr float kSunIntensity = 2.6f;
constexpr float kMoonIntensity = 0.30f;

// The same values the renderer used before the day cycle existed.
constexpr glm::vec3 kDayZenith{ 0.055f, 0.12f, 0.27f };
constexpr glm::vec3 kDayHorizon{ 0.34f, 0.50f, 0.65f };
constexpr glm::vec3 kDayAmbientSky{ 1.10f, 1.26f, 1.48f };
constexpr glm::vec3 kDayAmbientGround{ 0.52f, 0.60f, 0.70f };

constexpr glm::vec3 kNightZenith{ 0.002f, 0.004f, 0.016f };
constexpr glm::vec3 kNightHorizon{ 0.012f, 0.022f, 0.050f };
constexpr glm::vec3 kNightAmbientSky{ 0.17f, 0.21f, 0.36f };
constexpr glm::vec3 kNightAmbientGround{ 0.07f, 0.085f, 0.13f };

constexpr glm::vec3 kTwilightZenith{ 0.050f, 0.075f, 0.200f };
constexpr glm::vec3 kTwilightHorizon{ 0.90f, 0.40f, 0.20f };
constexpr glm::vec3 kTwilightAmbientSky{ 0.82f, 0.64f, 0.66f };
constexpr glm::vec3 kTwilightAmbientGround{ 0.46f, 0.32f, 0.26f };

}  // namespace

SkyState skyAtHour(float hours)
{
    const float wrapped = hours - kHoursPerDay * std::floor(hours / kHoursPerDay);
    // 0 at sunrise (6 h), pi/2 at noon, pi at sunset.
    const float angle = (wrapped - 6.0f) / 12.0f * std::numbers::pi_v<float>;
    // The path is tilted a little so that shadows do not run along an axis.
    const glm::vec3 sun = glm::normalize(glm::vec3(std::cos(angle), std::sin(angle), 0.28f));
    const float elevation = sun.y;

    SkyState state;
    Atmosphere& sky = state.atmosphere;
    sky.sunDirection = sun;
    sky.moonDirection = -sun;

    sky.dayAmount = smoothstep(-0.10f, 0.28f, elevation);
    sky.twilight = std::exp(-std::pow(elevation / 0.17f, 2.0f));
    sky.starVisibility = 1.0f - smoothstep(-0.22f, 0.02f, elevation);

    const auto blend = [&](const glm::vec3& night, const glm::vec3& twilight, const glm::vec3& day, float twilightWeight) {
        return glm::mix(glm::mix(night, day, sky.dayAmount), twilight, twilightWeight);
    };
    sky.zenith = blend(kNightZenith, kTwilightZenith, kDayZenith, sky.twilight * 0.7f);
    sky.horizon = blend(kNightHorizon, kTwilightHorizon, kDayHorizon, sky.twilight * 0.85f);
    sky.fog = sky.horizon;
    sky.ambientSky = blend(kNightAmbientSky, kTwilightAmbientSky, kDayAmbientSky, sky.twilight * 0.8f);
    sky.ambientGround = blend(kNightAmbientGround, kTwilightAmbientGround, kDayAmbientGround, sky.twilight * 0.8f);

    // Direct light: the sun above the horizon, the moon below it. Both fade to
    // nothing at the horizon, so the hand-over does not show.
    if (elevation >= 0.0f) {
        const float warm = smoothstep(0.02f, 0.45f, elevation);
        state.light.color = glm::mix(glm::vec3(1.0f, 0.50f, 0.24f), glm::vec3(1.0f, 0.94f, 0.84f), warm);
        state.light.intensity = kSunIntensity * smoothstep(0.0f, 0.15f, elevation);
        state.light.direction = glm::normalize(glm::vec3(sun.x, std::max(elevation, kMinLightElevation), sun.z));
    } else {
        const glm::vec3 moon = sky.moonDirection;
        state.light.color = glm::vec3(0.55f, 0.66f, 1.0f);
        state.light.intensity = kMoonIntensity * smoothstep(0.0f, 0.22f, moon.y);
        state.light.direction = glm::normalize(glm::vec3(moon.x, std::max(moon.y, kMinLightElevation), moon.z));
    }
    return state;
}

glm::vec3 underwaterFogColor(float dayAmount)
{
    return glm::vec3(0.035f, 0.17f, 0.25f) * (0.10f + 0.90f * dayAmount);
}

}  // namespace Engine::Render
