#ifndef VOLUMETRIC_GLSL
#define VOLUMETRIC_GLSL

#include "sky_common.glsl"

const float AIR_REFERENCE_HEIGHT = 63.0;
const float AIR_LOWEST = -20.0;
const float AIR_SHADOW_BIAS_BLOCKS = 0.75;
const float AIR_PI = 3.14159265359;
const float AIR_SHAFT_STRENGTH = 0.40;
const float AIR_SHAFT_MAX_RANGE = 144.0;
const float AIR_MIN_AMPLITUDE = 0.008;
const float AIR_FULL_STEPS_RANGE = 48.0;
const float AIR_NEGLIGIBLE = 0.0004;

float airOpticalDepth(float startHeight, float slope, float span, float density) {
    float scale = max(uFrame.weatherSky.z, 1.0);
    float floorHeight = AIR_REFERENCE_HEIGHT + AIR_LOWEST;
    float start = max(startHeight, floorHeight);
    float slanted = span;
    float level = 0.0;
    if (slope < -1e-4) {
        float toFloor = (start - floorHeight) / -slope;
        if (toFloor < span) {
            slanted = toFloor;
            level = span - toFloor;
        }
    }
    float x = slope * slanted / scale;
    float shape = abs(x) < 0.002 ? 1.0 - 0.5 * x : (1.0 - exp(-x)) / x;
    float atStart = exp(-(start - AIR_REFERENCE_HEIGHT) / scale);
    float atFloor = exp(-AIR_LOWEST / scale);
    return density * (atStart * slanted * shape + atFloor * level);
}

float airPatchiness(vec3 worldPosition) {
    vec3 drift = vec3(worldPosition.x + 1.8 * uFrame.fogRange.w, worldPosition.y * 1.7, worldPosition.z + 0.7 * uFrame.fogRange.w);
    return 0.70 + 0.60 * cloudNoise(drift * 0.012);
}

float airSunVisibility(float t, float viewDepth, vec3 camera, vec3 dir, inout int cascade, inout vec4 clipOrigin, inout vec4 clipDirection) {
    if (viewDepth <= 0.0 || viewDepth >= uFrame.cascadeSplits.w)
        return 1.0;
    int wanted = cascadeForDepth(viewDepth);
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (wanted != cascade) {
            cascade = wanted;
            mat4 m = uFrame.cascadeViewProj[cascade];
            clipOrigin = m * vec4(camera, 1.0);
            clipDirection = m * vec4(dir, 0.0);
        }
        vec4 clip = clipOrigin + clipDirection * t;
        vec3 ndc = clip.xyz / clip.w;
        vec2 uv = ndc.xy * 0.5 + 0.5;
        if (ndc.z > 0.0 && ndc.z < 1.0 && all(greaterThan(uv, vec2(0.01))) && all(lessThan(uv, vec2(0.99))))
            return sampleShadowTap(cascade, uv, ndc.z - AIR_SHADOW_BIAS_BLOCKS / max(uFrame.shadowDepthRange, 1.0));
        wanted = min(wanted + 1, 3);
    }
    return 1.0;
}

float airPhase(float cosTheta) {
    return 0.70 * cloudHenyeyGreenstein(cosTheta, 0.72) + 0.30 * cloudHenyeyGreenstein(cosTheta, -0.25);
}

const vec4 CLEAR_AIR = vec4(0.0, 0.0, 0.0, 1.0);

vec4 airBetween(vec3 dir, float distance, float openness, float jitter) {
    if (uFrame.fogColor.w > 0.5 || uFrame.airLight.w <= 0.0 || openness <= 0.002)
        return CLEAR_AIR;
    float range = min(distance, uFrame.fogRange.y);
    if (range < 0.5)
        return CLEAR_AIR;

    vec3 camera = uFrame.cameraPosition.xyz;
    vec3 origin = uFrame.worldOrigin.xyz;
    float startHeight = camera.y + origin.y;
    float density = uFrame.airLight.w * openness * airPatchiness(camera + origin + dir * min(0.5 * range, 80.0));

    float totalDepth = airOpticalDepth(startHeight, dir.y, range, density);
    if (totalDepth < AIR_NEGLIGIBLE)
        return CLEAR_AIR;
    float transmittance = exp(-totalDepth);

    vec3 sunDirection = normalize(uFrame.airDirection.xyz);
    float phase = airPhase(dot(dir, sunDirection * uFrame.airDirection.w));

    float amplitude = totalDepth * phase * dot(uFrame.airLight.rgb, vec3(0.2126, 0.7152, 0.0722));
    float lit = 1.0 - transmittance;
    float shaftRange = min(range, min(uFrame.cascadeSplits.w, AIR_SHAFT_MAX_RANGE));
    int maxCount = int(uFrame.weatherSky.w);
    if (maxCount > 0 && amplitude > AIR_MIN_AMPLITUDE && shaftRange > 1.0) {
        int count = min(maxCount, max(4, int(ceil(float(maxCount) * sqrt(shaftRange / AIR_FULL_STEPS_RANGE)))));
        vec3 forwardRow = vec3(uFrame.view[0][2], uFrame.view[1][2], uFrame.view[2][2]);
        float depthAtCamera = -(uFrame.view * vec4(camera, 1.0)).z;
        float depthSlope = -dot(forwardRow, dir);
        float squareCount = float(count * count);
        float previous = 1.0;
        float marched = 0.0;
        int cascade = -1;
        vec4 clipOrigin = vec4(0.0);
        vec4 clipDirection = vec4(0.0);
        for (int i = 0; i < count; ++i) {
            float nearT = shaftRange * float(i * i) / squareCount;
            float farT = shaftRange * float((i + 1) * (i + 1)) / squareCount;
            float t = mix(nearT, farT, jitter);
            float next = exp(-airOpticalDepth(startHeight, dir.y, farT, density));
            marched += (previous - next) * airSunVisibility(t, depthAtCamera + t * depthSlope, camera, dir, cascade, clipOrigin, clipDirection);
            previous = next;
        }
        lit = marched + (previous - transmittance);
    }

    float cloudy = 1.0;
    if (amplitude > 0.5 * AIR_MIN_AMPLITUDE)
        cloudy = cloudShadow(camera + origin + dir * (0.5 * range), normalize(uFrame.sunDirection.xyz));
    vec3 sunInScatter = uFrame.airLight.rgb * (AIR_PI * phase * AIR_SHAFT_STRENGTH * mix(1.0, cloudy, 0.8)) * lit;
    vec3 skyInScatter = skyBaseColor(dir, sunDirection) * (1.0 - transmittance);
    return vec4(skyInScatter + sunInScatter, transmittance);
}

#endif
