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

constexpr float kMinLightElevation = 0.12f;
constexpr float kSunIntensity = 2.6f;
constexpr float kMoonIntensity = 0.30f;
constexpr float kFogEndFraction = 0.97f;
constexpr float kMinFogEnd = 48.0f;
constexpr float kMinFogBand = 4.0f;
constexpr float kMaxFogBand = 64.0f;
constexpr float kClearHaze = 0.00055f;
constexpr float kTwilightHaze = 0.0014f;
constexpr float kHazeHeight = 38.0f;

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
}

SkyState skyAtHour(float hours)
{
    const float wrapped = hours - kHoursPerDay * std::floor(hours / kHoursPerDay);
    const float angle = (wrapped - 6.0f) / 12.0f * std::numbers::pi_v<float>;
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

    if (elevation >= 0.0f) {
        const float warm = smoothstep(0.02f, 0.45f, elevation);
        state.light.color = glm::mix(glm::vec3(1.0f, 0.50f, 0.24f), glm::vec3(1.0f, 0.94f, 0.84f), warm);
        state.light.intensity = kSunIntensity * smoothstep(0.0f, 0.15f, elevation);
        state.light.direction = glm::normalize(glm::vec3(sun.x, std::max(elevation, kMinLightElevation), sun.z));
        sky.airLight = state.light.color * kSunIntensity * smoothstep(0.0f, 0.10f, elevation);
        sky.airDirection = sun;
    } else {
        const glm::vec3 moon = sky.moonDirection;
        state.light.color = glm::vec3(0.55f, 0.66f, 1.0f);
        state.light.intensity = kMoonIntensity * smoothstep(0.0f, 0.22f, moon.y);
        state.light.direction = glm::normalize(glm::vec3(moon.x, std::max(moon.y, kMinLightElevation), moon.z));
        sky.airLight = state.light.color * kMoonIntensity * 1.6f * smoothstep(0.0f, 0.22f, moon.y);
        sky.airDirection = moon;
    }
    sky.hazeDensity = kClearHaze + kTwilightHaze * sky.twilight;
    sky.hazeHeight = kHazeHeight;
    return state;
}

namespace {
float luminance(const glm::vec3& color)
{
    return glm::dot(color, glm::vec3(0.2126f, 0.7152f, 0.0722f));
}

glm::vec3 tinted(const glm::vec3& color, const glm::vec3& tint, float strength)
{
    return color * glm::mix(glm::vec3(1.0f), tint, strength);
}
}

void applyHaze(SkyState& state, float temperature, float humidity)
{
    Atmosphere& sky = state.atmosphere;
    const float warm = smoothstep(0.05f, 0.45f, temperature);
    const float cold = 1.0f - smoothstep(-0.50f, -0.15f, temperature);
    const float damp = smoothstep(0.02f, 0.40f, humidity);
    const float dry = 1.0f - smoothstep(-0.40f, -0.05f, humidity);
    const float thick = warm * damp;
    const float dust = warm * dry;
    const float clear = cold * (1.0f - 0.5f * damp);

    const float visible = 0.30f + 0.70f * sky.dayAmount;
    const glm::vec3 green{ 0.80f, 0.95f, 0.82f };
    const glm::vec3 dusty{ 1.00f, 0.86f, 0.68f };
    const glm::vec3 pale{ 0.88f, 0.95f, 1.06f };
    const auto apply = [&](const glm::vec3& color, float scale) {
        glm::vec3 result = tinted(color, green, 0.80f * thick * visible * scale);
        result = tinted(result, dusty, 0.70f * dust * visible * scale);
        return tinted(result, pale, 0.60f * clear * visible * scale);
    };
    sky.fog = apply(sky.fog, 1.0f);
    sky.horizon = apply(sky.horizon, 0.7f);
    sky.zenith = apply(sky.zenith, 0.25f);
    sky.fogScale *= 1.0f - (0.08f * thick + 0.04f * dust) * visible + 0.08f * clear * visible;
    sky.hazeDensity *= 1.0f + (0.70f * thick + 0.30f * dust - 0.35f * clear) * visible;
}

void applyWeather(SkyState& state, float overcast, float precipitation)
{
    Atmosphere& sky = state.atmosphere;
    const float cover = std::clamp(overcast, 0.0f, 1.0f);
    const float falling = std::clamp(precipitation, 0.0f, 1.0f);
    if (cover <= 0.0f && falling <= 0.0f)
        return;

    const glm::vec3 cool{ 0.94f, 0.98f, 1.04f };
    const glm::vec3 greyHorizon = glm::vec3(luminance(sky.horizon)) * cool;
    sky.horizon = glm::mix(sky.horizon, greyHorizon, 0.85f * cover);
    sky.zenith = glm::mix(sky.zenith, sky.horizon * 0.74f, 0.90f * cover);
    sky.fog = glm::mix(sky.fog, glm::vec3(luminance(sky.fog)) * cool, 0.85f * cover);

    sky.ambientSky = glm::mix(sky.ambientSky, glm::vec3(luminance(sky.ambientSky)) * cool, 0.65f * cover) * (1.0f - 0.16f * cover);
    sky.ambientGround = glm::mix(sky.ambientGround, glm::vec3(luminance(sky.ambientGround)) * cool, 0.65f * cover) * (1.0f - 0.10f * cover);
    state.light.intensity *= 1.0f - 0.80f * cover;
    state.light.color = glm::mix(state.light.color, glm::vec3(1.0f), 0.6f * cover);

    const float gloom = 1.0f - sky.dayAmount * (1.0f - (1.0f - 0.16f * cover) * (1.0f - 0.40f * falling));
    sky.horizon *= gloom;
    sky.zenith *= gloom * (1.0f - 0.18f * falling * sky.dayAmount);
    sky.fog *= gloom;

    sky.twilight *= 1.0f - 0.75f * cover;
    sky.starVisibility *= 1.0f - cover;
    sky.fogScale *= 1.0f - 0.06f * cover - 0.06f * falling;
    sky.airLight *= 1.0f - 0.85f * cover;
    sky.hazeDensity *= 1.0f + 0.50f * cover + 0.90f * falling;
    sky.hazeHeight *= 1.0f + 0.30f * falling;
}

void applyThunder(SkyState& state, float thunder)
{
    const float dark = std::clamp(thunder, 0.0f, 1.0f);
    if (dark <= 0.0f)
        return;
    Atmosphere& sky = state.atmosphere;
    const glm::vec3 slate{ 0.86f, 0.94f, 1.0f };
    sky.horizon *= glm::mix(glm::vec3(1.0f), slate * 0.46f, dark);
    sky.zenith *= glm::mix(glm::vec3(1.0f), slate * 0.36f, dark);
    sky.fog *= glm::mix(glm::vec3(1.0f), slate * 0.52f, dark);
    sky.ambientSky *= 1.0f - 0.26f * dark;
    sky.ambientGround *= 1.0f - 0.16f * dark;
    state.light.intensity *= 1.0f - 0.55f * dark;
    sky.airLight *= 1.0f - 0.60f * dark;
    sky.fogScale *= 1.0f - 0.05f * dark;
}

void applyLightning(SkyState& state, float flash)
{
    const float level = std::clamp(flash, 0.0f, 1.0f);
    if (level <= 0.0f)
        return;
    Atmosphere& sky = state.atmosphere;
    const glm::vec3 glow{ 0.62f, 0.70f, 1.0f };
    const float lit = level * level * std::sqrt(level);
    sky.zenith += glow * (0.46f * lit);
    sky.horizon += glow * (0.70f * lit);
    sky.fog += glow * (0.50f * lit);
    sky.ambientSky += glow * (1.50f * lit);
    sky.ambientGround += glow * (0.65f * lit);
    sky.starVisibility *= 1.0f - level;
}

glm::vec3 underwaterFogColor(float dayAmount)
{
    return glm::vec3(0.035f, 0.17f, 0.25f) * (0.10f + 0.90f * dayAmount);
}

FogRange terrainFogRange(float renderDistanceBlocks, float thinning)
{
    const float end = std::max(kMinFogEnd, kFogEndFraction * renderDistanceBlocks * std::clamp(thinning, 0.3f, 1.0f));
    const float band = std::clamp(end * 0.1f, kMinFogBand, kMaxFogBand);
    return { end - band, end };
}
}
