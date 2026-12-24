#version 450
#extension GL_GOOGLE_include_directive : require

#include "color.glsl"
#include "shared.glsl"
#include "shadow_sampling.glsl"
#include "biome_tint.glsl"
#include "fog.glsl"
#include "light.glsl"
#include "sky_common.glsl"
#include "clouds.glsl"
#include "volumetric.glsl"
#include "wind.glsl"

layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec3 vPosition;
layout(location = 2) in vec2 vLight;
layout(location = 3) in float vDepth;

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outData;

const float WAVE_STRENGTH = 0.35;
const float DEPTH_CAP = 8.0;

float waveVisibility(float footprint, float waveNumber) {
    return 1.0 - smoothstep(0.35, 1.2, footprint * waveNumber);
}

const vec2 WAVE_DIRECTIONS[12] = vec2[12](
    vec2(0.9363, 0.3511), vec2(-0.3511, 0.9363), vec2(-0.9363, -0.3511), vec2(0.3511, -0.9363),
    vec2(-0.4061, 0.9138), vec2(-0.9138, -0.4061), vec2(0.4061, -0.9138), vec2(0.9138, 0.4061),
    vec2(0.7593, -0.6508), vec2(0.6508, 0.7593), vec2(-0.7593, 0.6508), vec2(-0.6508, -0.7593));
const float WAVE_NUMBER[3] = float[3](1.62, 3.05, 4.89);
const float WAVE_FOOTPRINT_NUMBER[3] = float[3](1.9, 3.1, 5.3);
const float WAVE_SPEED[3] = float[3](1.25, 1.85, 2.35);
const float WAVE_SLOPE[3] = float[3](0.222, 0.177, 0.092);

vec3 waveField(vec2 p, float t, float footprint, float windy, vec2 windDir) {
    float influence = smoothstep(0.03, 0.18, windy);
    float chop = clamp(0.62 + 1.5 * windy, 0.62, 2.0);
    float gust = smoothstep(0.30, 0.80, windGustField(p));
    float boost = 1.0 + 0.55 * gust * smoothstep(0.08, 0.40, windy);
    float warpA = valueNoise2(p * 0.23 + vec2(t * 0.03, -t * 0.02)) * 4.5;
    float warpB = valueNoise2(p * 0.61 + vec2(-t * 0.05, t * 0.04) + 9.0) * 4.5;
    float swellPatch = 0.45 + 0.95 * valueNoise2(p * 0.11 + 4.0);

    vec2 slope = vec2(0.0);
    float height = 0.0;
    for (int band = 0; band < 3; ++band) {
        float visible = waveVisibility(footprint, WAVE_FOOTPRINT_NUMBER[band]);
        if (visible <= 0.0)
            continue;
        float k = WAVE_NUMBER[band];
        float warp = band == 1 ? warpB : warpA;
        float amplitude = WAVE_SLOPE[band] * visible * (band == 0 ? swellPatch : 1.0) * chop * boost;
        for (int j = 0; j < 4; ++j) {
            vec2 d = WAVE_DIRECTIONS[band * 4 + j];
            float align = max(dot(d, windDir), 0.0);
            float weight = mix(j == 0 ? 1.0 : 0.0, align * align, influence);
            if (weight <= 0.001)
                continue;
            float arg = dot(p, d) * k - t * WAVE_SPEED[band] + warp;
            slope += d * (cos(arg) * amplitude * weight);
            height += sin(arg) * (amplitude * weight / k);
        }
    }

    vec2 drift = uFrame.windDrift.xy;
    slope += valueNoiseSlope2((p - drift * 0.25) * 1.7) * (0.10 * chop * boost * waveVisibility(footprint, 6.0));

    float coarse = waveVisibility(footprint, 17.0);
    if (coarse > 0.01) {
        vec2 ripple = valueNoiseSlope2((p - drift * 0.35) * 5.5) * coarse;
        float fine = waveVisibility(footprint, 28.0);
        if (fine > 0.01)
            ripple += valueNoiseSlope2((p - drift * 0.5) * 9.0) * fine;
        slope += ripple * (0.045 * (0.7 + 0.9 * windy) * boost);
    }
    return vec3(slope, height);
}

vec2 rainRipples(vec2 p, float t, float footprint, float rain) {
    float visible = rain * (1.0 - smoothstep(0.05, 0.18, footprint));
    if (visible <= 0.01)
        return vec2(0.0);
    vec2 slope = vec2(0.0);
    for (int layer = 0; layer < 2; ++layer) {
        vec2 q = p * (layer == 0 ? 1.2 : 1.9) + float(layer) * 17.3;
        ivec2 cell = ivec2(floor(q));
        vec2 local = fract(q) - 0.5;
        float seed = hashToUnit(hashBlock(ivec3(cell, 31 + layer)));
        float spread = hashToUnit(hashBlock(ivec3(cell, 53 + layer)));
        vec2 center = (vec2(seed, spread) - 0.5) * 0.30;
        float age = fract(t * (0.55 + 0.35 * spread) + seed * 7.0);
        float striking = step(seed * 0.8 + 0.1, visible);
        vec2 d = local - center;
        float r = max(length(d), 1e-3);
        float ring = r - age * 0.42;
        float envelope = (1.0 - age) * (1.0 - age) * exp(-ring * ring * 260.0) * striking;
        slope += d / r * cos(ring * 62.0) * envelope * 0.55;
    }
    return slope * visible;
}

float flowStreaks(vec2 p, vec2 direction, float t, float footprint) {
    vec2 across = vec2(-direction.y, direction.x);
    float along = dot(p, direction);
    float side = dot(p, across);
    float phase0 = fract(t * 0.60);
    float phase1 = fract(t * 0.60 + 0.5);
    float weight0 = 1.0 - abs(2.0 * phase0 - 1.0);
    float a = valueNoise2(vec2(along * 0.45 - phase0 * 1.6, side * 1.5));
    float b = valueNoise2(vec2(along * 0.45 - phase1 * 1.6 + 7.3, side * 1.5 + 3.1));
    float n = mix(b, a, weight0);
    return smoothstep(0.55, 0.85, n) * (1.0 - smoothstep(0.20, 0.55, footprint * 1.5));
}

float fallingStreaks(float across, float height, float t) {
    float coarse = valueNoise2(vec2(across * 2.6, height * 0.65 + t * 3.0));
    float fine = valueNoise2(vec2(across * 6.5 + 4.1, height * 1.8 + t * 5.2));
    return smoothstep(0.50, 0.80, coarse * 0.65 + fine * 0.35);
}

void main() {
    float time = uFrame.fogRange.w;
    float dayAmount = uFrame.fogRange.z;
    bool underwater = uFrame.fogColor.w > 0.5;

    vec3 toCamera = uFrame.cameraPosition.xyz - vPosition;
    float distanceToCamera = length(toCamera);
    vec3 V = toCamera / max(distanceToCamera, 1e-4);
    vec3 worldPosition = vPosition + uFrame.worldOrigin.xyz;

    vec3 faceNormal = normalize(vNormal);
    if (dot(faceNormal, V) < 0.0)
        faceNormal = -faceNormal;

    bool surface = abs(faceNormal.y) > 0.9;
    float footprint = max(length(dFdx(worldPosition)), length(dFdy(worldPosition)));
    bool wall = abs(faceNormal.y) < 0.5;
    vec3 N = faceNormal;
    vec3 slopeNormal = normalize(cross(dFdx(vPosition), dFdy(vPosition)));
    if (slopeNormal.y < 0.0)
        slopeNormal = -slopeNormal;
    float windy = clamp(uFrame.wind.w, 0.0, 1.3);
    vec2 windDirection = uFrame.wind.xz;
    vec3 waves = vec3(0.0);
    vec2 downhill = surface ? slopeNormal.xz / max(slopeNormal.y, 0.2) : vec2(0.0);
    float runs = smoothstep(0.03, 0.16, length(downhill));
    float flowAngle = floor(atan(downhill.y, downhill.x) * (4.0 / 3.14159265) + 0.5) * (3.14159265 / 4.0);
    vec2 flowDirection = vec2(cos(flowAngle), sin(flowAngle));
    if (surface) {
        waves = waveField(worldPosition.xz, time, footprint, windy, windDirection);
        vec2 slope = waves.xy + rainRipples(worldPosition.xz, time, footprint, uFrame.weather.x);
        N = normalize(vec3(-slope.x * WAVE_STRENGTH, faceNormal.y, -slope.y * WAVE_STRENGTH));
    }

    float skyLevel = clamp(vLight.x, 0.0, 1.0);
    float skyBrightness = lightCurve(skyLevel);
    float blockBrightness = lightCurve(clamp(vLight.y, 0.0, 1.0));

    vec3 L = normalize(uFrame.sunDirection.xyz);
    float exposure = max(uFrame.sunColor.w, 0.0001);

    if (underwater) {
        vec3 inside = underwaterFogColor(dayAmount) * 2.2;
        outColor = vec4(toScene(inside * exposure), 0.55);
        outData = vec4(0.0, 0.0, 0.0, 0.5);
        return;
    }

    float sunVisibility = sampleSunShadow(vPosition, faceNormal, L);
    if (skyBrightness > 0.02 && uFrame.sunDirection.w > 0.02 && sunVisibility > 0.0)
        sunVisibility *= cloudShadow(worldPosition, L, time);
    vec3 radiance = uFrame.sunColor.rgb * uFrame.sunDirection.w * sunExposure(skyLevel);

    float NoV = clamp(dot(N, V), 0.0, 1.0);
    float fresnel = min(0.02 + 0.98 * pow(1.0 - NoV, 5.0), 0.62);

    vec3 R = reflect(-V, N);
    R.y = abs(R.y);
    vec3 reflection = vec3(0.0);
    if (skyBrightness > 0.02) {
        vec3 skyReflection = skyBaseColor(R, normalize(uFrame.sunDirection.xyz));
        vec4 clouds = cloudLayer(worldPosition, R, time, 6, false, interleavedGradientNoise(gl_FragCoord.xy));
        reflection = (skyReflection * clouds.a + clouds.rgb) * skyBrightness;
    }

    float depth = surface ? vDepth : DEPTH_CAP;
    float deepness = 1.0 - exp(-depth * 0.32);
    vec3 waterFactor = biomeFactor(worldPosition.xz, TINT_WATER);
    vec3 shallowTint = vec3(0.08, 0.50, 0.52) * waterFactor;
    vec3 deepTint = vec3(0.025, 0.17, 0.38) * waterFactor;
    vec3 tint = mix(shallowTint, deepTint, deepness);

    float upness = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 ambient = mix(uFrame.ambientGround.rgb, uFrame.ambientSky.rgb, upness) * skyBrightness +
                   blockLightColor(clamp(vLight.y, 0.0, 1.0)) * (BLOCK_LIGHT_INTENSITY * blockBrightness) + CAVE_AMBIENT;
    vec3 body = tint * (ambient * 0.34 + radiance * max(dot(N, L), 0.0) * sunVisibility * 0.18);

    body += shallowTint * radiance * sunVisibility * (1.0 - deepness) * 0.05;

    vec3 H = normalize(V + L);
    float NoH = max(dot(N, H), 0.0);
    float normalVariance = min(0.5 * (dot(dFdx(N), dFdx(N)) + dot(dFdy(N), dFdy(N))), 0.2);
    float glintAlpha2 = 2.0 / (700.0 + 2.0) + normalVariance;
    float glintPower = 2.0 / glintAlpha2 - 2.0;
    vec3 glint = radiance * (pow(NoH, glintPower) * 4.0 * (glintPower + 2.0) / 702.0 + pow(NoH, 60.0) * 0.20) * sunVisibility;

    vec3 color = mix(body, reflection, fresnel) + glint * (0.2 + fresnel);

    float foam = 0.0;
    if (surface) {
        vec2 foamCoord = worldPosition.xz * 2.6 + vec2(time * 0.30, -time * 0.21);
        float lace = valueNoise2(foamCoord) * 0.6 + valueNoise2(foamCoord * 2.3 + 4.0) * 0.4;
        float lap = 0.5 + 0.5 * sin(time * 1.1 + worldPosition.x * 0.35 + worldPosition.z * 0.27);
        float reach = 0.55 + (0.30 + 0.30 * windy) * lap;
        foam = (1.0 - smoothstep(reach - 0.30, reach + 0.10, vDepth + (lace - 0.5) * 0.9)) * smoothstep(0.25, 0.60, lace + 0.15);
        foam *= 1.0 - smoothstep(30.0, 90.0, distanceToCamera);

        float capping = smoothstep(0.40, 0.75, windy);
        if (capping > 0.0) {
            float breakup = valueNoise2((worldPosition.xz - uFrame.windDrift.xy * 0.35) * 2.4);
            float crest = smoothstep(0.55, 1.0, waves.z / (0.20 * (0.62 + 1.5 * windy)) + (breakup - 0.5) * 0.7);
            foam = max(foam, crest * capping * 0.85 * (1.0 - smoothstep(35.0, 110.0, distanceToCamera)));
        }
    }
    if (runs > 0.0) {
        float streaks = flowStreaks(worldPosition.xz, flowDirection, time, footprint) * runs;
        foam = max(foam, streaks * 0.55);
    }
    if (wall) {
        float across = abs(faceNormal.x) > 0.5 ? worldPosition.z : worldPosition.x;
        float falling = fallingStreaks(across, worldPosition.y, time) * (1.0 - smoothstep(0.30, 0.8, footprint * 2.0));
        foam = max(foam, falling * 0.80);
    }
    vec3 foamColor = vec3(0.92, 0.96, 1.0) * (ambient * 0.9 + radiance * sunVisibility * 0.28);
    color = mix(color, foamColor, foam * 0.85);

    color = mix(color, applyFog(color, -toCamera), mix(0.12, 1.0, skyBrightness));
    color = applyAir(color, -V, distanceToCamera, mix(0.10, 1.0, skyBrightness), interleavedGradientNoise(gl_FragCoord.xy));

    float alpha = mix(0.34, 0.93, deepness);
    alpha = mix(alpha, 0.97, fresnel);
    alpha = clamp(alpha + length(glint) * 0.05, 0.0, 1.0);
    alpha = max(alpha, foam * 0.92);
    outColor = vec4(toScene(color * exposure), alpha);
    outData = vec4(0.0, 0.0, 0.0, 0.5);
}
