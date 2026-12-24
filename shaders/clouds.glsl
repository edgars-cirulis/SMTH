#ifndef CLOUDS_GLSL
#define CLOUDS_GLSL

const float CLOUD_BASE = 200.0;
const float CLOUD_TOP = 292.0;
const float CLOUD_SIGMA = 0.060;
const float CIRRUS_DRIFT = 0.87;
const vec3 LIGHTNING_TINT = vec3(0.60, 0.72, 1.0);

const float NOISE_SIZE = 128.0;

float cloudNoise(vec3 x) {
    vec3 i = floor(x);
    vec3 f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    vec3 c = mod(i, NOISE_SIZE);
    vec2 v = textureLod(tNoise, vec3((c.xy + f.xy + 0.5) / NOISE_SIZE, (c.z + 0.5) / NOISE_SIZE), 0.0).rg;
    return mix(v.x, v.y, f.z);
}

float cloudThreshold(float time) {
    return 0.425 + 0.030 * sin(time * 0.0031) + 0.02 * sin(time * 0.0097 + 1.3) - uFrame.weatherSky.x;
}

float cloudPatches(vec2 xz, float time) {
    vec2 q = (xz - uFrame.windDrift.xy) * 0.0019;
    return cloudNoise(vec3(q, 1.7)) * 0.56 + cloudNoise(vec3(q * 2.3 + 9.1, 3.1)) * 0.29 + cloudNoise(vec3(q * 5.1 + 2.7, 5.3)) * 0.15;
}

const float CLOUD_PATCH_SLOPE = 0.0082;

float cloudDensity(vec3 p, float time, float threshold, int detail, out float emptyReach) {
    emptyReach = 0.0;
    float h = (p.y - CLOUD_BASE) / (CLOUD_TOP - CLOUD_BASE);
    if (h <= 0.0 || h >= 1.0)
        return 0.0;
    float patches = cloudPatches(p.xz, time);
    float shape = smoothstep(threshold, threshold + 0.17, patches);
    if (shape <= 0.0) {
        emptyReach = (threshold - patches) / CLOUD_PATCH_SLOPE;
        return 0.0;
    }

    float towers = cloudNoise(vec3(p.xz * 0.0034 + 7.7, 2.2));
    float height = (0.40 + 0.60 * shape) * (0.62 + 0.76 * towers);
    float profile = smoothstep(0.0, 0.12, h) * (1.0 - smoothstep(0.30 * height, height, h));
    float ceiling = shape * profile;
    if (ceiling * 3.2 <= 0.004)
        return 0.0;

    vec3 q = vec3(p.x - uFrame.windDrift.x, p.y * 1.3, p.z - uFrame.windDrift.y) * 0.0235;
    float coarse = cloudNoise(q);
    float fine = mix(coarse, 1.0 - abs(2.0 * coarse - 1.0), 0.45) * 0.60;
    if (detail > 1)
        fine += cloudNoise(q * 2.7 + 5.2) * 0.27;
    if (detail > 2)
        fine += cloudNoise(q * 7.1 + 1.9) * 0.13;
    float weight = detail > 2 ? 1.0 : (detail > 1 ? 0.87 : 0.60);
    fine = smoothstep(0.20, 0.80, fine / weight);

    float d = ceiling;
    d -= (1.0 - fine) * (0.42 + 0.60 * h) * (1.0 - 0.45 * shape);
    return clamp(d * 3.2, 0.0, 1.0);
}

float cloudDensity(vec3 p, float time, float threshold, int detail) {
    float emptyReach;
    return cloudDensity(p, time, threshold, detail, emptyReach);
}

float cloudHenyeyGreenstein(float cosTheta, float g) {
    float g2 = g * g;
    float base = 1.0 + g2 - 2.0 * g * cosTheta;
    return (1.0 - g2) / (12.566371 * base * sqrt(base));
}

vec3 cloudScatterPhases(float cosTheta) {
    vec3 phases;
    float weight = 1.0;
    float spread = 1.0;
    for (int order = 0; order < 3; ++order) {
        float phase = mix(cloudHenyeyGreenstein(cosTheta, -0.18 * spread), cloudHenyeyGreenstein(cosTheta, 0.62 * spread), 0.45) * 12.566371;
        phases[order] = weight * phase;
        weight *= 0.45;
        spread *= 0.5;
    }
    return phases * 0.15;
}

float cloudScatter(vec3 phases, float lightDepth) {
    return dot(phases, exp(-lightDepth * vec3(1.0, 0.40, 0.16)));
}

vec2 cloudSlab(vec3 ro, vec3 rd) {
    if (abs(rd.y) < 1e-4)
        return (ro.y > CLOUD_BASE && ro.y < CLOUD_TOP) ? vec2(0.0, 4000.0) : vec2(0.0, 0.0);
    float ta = (CLOUD_BASE - ro.y) / rd.y;
    float tb = (CLOUD_TOP - ro.y) / rd.y;
    float t0 = max(min(ta, tb), 0.0);
    float t1 = max(ta, tb);
    return vec2(t0, t1);
}

float cloudLightning(vec3 p, vec3 strikeA, vec3 strikeB, float glowA, float glowB) {
    float light = 0.0;
    if (glowA > 0.003) {
        float d = length(p - strikeA);
        light += glowA * glowA * (exp(-d / 420.0) + 0.10 * exp(-d / 1500.0));
    }
    if (glowB > 0.003) {
        float d = length(p - strikeB);
        light += glowB * glowB * (exp(-d / 420.0) + 0.10 * exp(-d / 1500.0));
    }
    return light;
}

vec4 cloudLayer(vec3 ro, vec3 rd, float time, int steps, bool lit, float jitter) {
    if (abs(rd.y) <= 0.010)
        return vec4(0.0, 0.0, 0.0, 1.0);
    vec2 slab = cloudSlab(ro, rd);
    float t0 = slab.x;
    float t1 = min(slab.y, t0 + 2600.0);
    if (t1 <= t0 + 0.01)
        return vec4(0.0, 0.0, 0.0, 1.0);

    int count = int(clamp((t1 - t0) / (lit ? 40.0 : 75.0), float(steps), float(steps) * 2.5));
    float stepLength = (t1 - t0) / float(count);
    vec3 sunDir = normalize(uFrame.sunDirection.xyz);
    float cosTheta = dot(rd, sunDir);
    vec3 phases = cloudScatterPhases(cosTheta);
    float threshold = cloudThreshold(time);
    vec3 sunRadiance = uFrame.sunColor.rgb * uFrame.sunDirection.w;
    vec3 skyTop = uFrame.ambientSky.rgb;
    vec3 skyBottom = mix(uFrame.ambientGround.rgb, uFrame.skyHorizon.rgb * 1.2, 0.55 * uFrame.skyHorizon.w + 0.15);

    vec3 cameraAbsolute = uFrame.cameraPosition.xyz + uFrame.worldOrigin.xyz;
    float cloudMid = CLOUD_BASE + 0.35 * (CLOUD_TOP - CLOUD_BASE);
    vec3 strikeA = cameraAbsolute + vec3(uFrame.strikeA.x, 0.0, uFrame.strikeA.z);
    vec3 strikeB = cameraAbsolute + vec3(uFrame.strikeB.x, 0.0, uFrame.strikeB.z);
    strikeA.y = cloudMid;
    strikeB.y = cloudMid;
    float glowA = uFrame.strikeInfo.z;
    float glowB = uFrame.strikeInfo.w;
    float gloom = 1.0 - 0.35 * uFrame.storm.z;
    float heavy = clamp(uFrame.weatherSky.x * 5.0, 0.0, 1.0);

    vec3 color = vec3(0.0);
    float transmittance = 1.0;
    float horizontalStep = max(stepLength * length(rd.xz), 1e-3);
    for (int i = 0; i < count; ++i) {
        float t = t0 + (float(i) + jitter) * stepLength;
        vec3 p = ro + rd * t;
        float emptyReach;
        float density = cloudDensity(p, time, threshold, lit && t < 900.0 ? 3 : 2, emptyReach);
        if (density <= 0.004) {
            i += int(min(emptyReach / horizontalStep, float(count)));
            continue;
        }

        float h = clamp((p.y - CLOUD_BASE) / (CLOUD_TOP - CLOUD_BASE), 0.0, 1.0);
        float lightDepth = 0.35 + 1.4 * (1.0 - h);
        if (lit && density > 0.08) {
            float tau = 0.0;
            tau += cloudDensity(p + sunDir * 7.0, time, threshold, 1) * 7.0;
            tau += cloudDensity(p + sunDir * 22.0, time, threshold, 1) * 15.0;
            tau += cloudDensity(p + sunDir * 55.0, time, threshold, 1) * 33.0;
            tau += cloudDensity(p + sunDir * 110.0, time, threshold, 1) * 55.0;
            lightDepth = tau * CLOUD_SIGMA;
        }
        vec3 direct = sunRadiance * cloudScatter(phases, lightDepth);
        vec3 ambient = mix(skyBottom, skyTop, h) * 0.36 * (1.0 - 2.4 * uFrame.weatherSky.x * (1.0 - 0.6 * h)) * mix(gloom, 1.0, h);
        if (heavy > 0.01)
            ambient *= mix(1.0, 0.42 + 1.05 * cloudNoise(vec3((p.xz - uFrame.windDrift.xy) * 0.0075, 14.3)), heavy * (1.0 - 0.6 * h));
        vec3 scattered = direct + ambient;
        if (glowA + glowB > 0.003)
            scattered += LIGHTNING_TINT * (7.0 * cloudLightning(p, strikeA, strikeB, glowA, glowB));

        float absorbed = 1.0 - exp(-density * CLOUD_SIGMA * stepLength);
        color += transmittance * absorbed * scattered;
        transmittance *= 1.0 - absorbed;
        if (transmittance < 0.015)
            break;
    }

    float haze = 1.0 - exp(-t0 * 0.00020);
    color = mix(color, uFrame.skyHorizon.rgb * (1.0 - transmittance), haze);
    transmittance = mix(transmittance, 1.0, haze * 0.75);
    float level = smoothstep(0.010, 0.075, abs(rd.y));
    return vec4(color * level, mix(1.0, transmittance, level));
}

const float CIRRUS_HEIGHT = 540.0;

vec4 cirrusLayer(vec3 ro, vec3 rd, float time) {
    if (rd.y <= 0.015)
        return vec4(0.0, 0.0, 0.0, 1.0);
    float t = (CIRRUS_HEIGHT - ro.y) / rd.y;
    vec2 p = ro.xz + rd.xz * t - uFrame.windDrift.xy * CIRRUS_DRIFT;
    vec2 q = p * vec2(0.0019, 0.0070);
    q.x += 1.4 * cloudNoise(vec3(p * 0.0011, 11.0));
    float streaks = cloudNoise(vec3(q, 7.3)) * 0.46 + cloudNoise(vec3(q * 2.1 + 3.7, 8.1)) * 0.26 + cloudNoise(vec3(q * 4.6 + 1.3, 9.4)) * 0.16 +
                    cloudNoise(vec3(q.x * 1.6, q.y * 11.0, 4.4)) * 0.12;
    float cover = smoothstep(0.52, 0.80, streaks);
    float fade = smoothstep(0.015, 0.20, rd.y) * (1.0 - 0.7 * uFrame.weatherSky.x * 5.0);
    float alpha = clamp(cover * 0.42 * fade, 0.0, 0.8);
    if (alpha <= 0.002)
        return vec4(0.0, 0.0, 0.0, 1.0);

    vec3 sunDir = normalize(uFrame.sunDirection.xyz);
    float cosTheta = dot(rd, sunDir);
    vec3 sunRadiance = uFrame.sunColor.rgb * uFrame.sunDirection.w;
    float forward = pow(max(cosTheta, 0.0), 14.0);
    vec3 lit = sunRadiance * (0.10 + 0.34 * forward) * (1.0 - 0.45 * cover) + uFrame.ambientSky.rgb * 0.10;
    return vec4(lit * alpha, 1.0 - alpha);
}

const float CLOUD_MAP_SPAN = 1536.0;
const float CLOUD_MAP_TEXEL = CLOUD_MAP_SPAN / 256.0;

vec2 towardClouds(vec3 worldPosition, vec3 toSun) {
    float climb = max(0.5 * (CLOUD_BASE + CLOUD_TOP) - worldPosition.y, 0.0) / max(toSun.y, 0.08);
    return worldPosition.xz + toSun.xz * climb;
}

vec2 cloudMapCenter() {
    vec2 center = towardClouds(uFrame.cameraPosition.xyz + uFrame.worldOrigin.xyz, normalize(uFrame.sunDirection.xyz));
    return floor(center / CLOUD_MAP_TEXEL) * CLOUD_MAP_TEXEL;
}

float cloudShade(vec2 xz, float time) {
    float threshold = cloudThreshold(time);
    return mix(0.30, 1.0, exp(-2.4 * smoothstep(threshold, threshold + 0.17, cloudPatches(xz, time))));
}

float cloudShadow(vec3 worldPosition, vec3 toSun) {
    if (toSun.y < 0.08 || worldPosition.y > CLOUD_TOP)
        return 1.0;
    return textureLod(tCloudShadow, (towardClouds(worldPosition, toSun) - cloudMapCenter()) / CLOUD_MAP_SPAN + 0.5, 0.0).r;
}

#endif
