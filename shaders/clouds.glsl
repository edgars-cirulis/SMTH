// Clouds: a slab of drifting cumulus between CLOUD_BASE and CLOUD_TOP. The same shapes are seen
// from the sky (sky.frag), mirrored in water (water.frag) and thrown as shadows on the ground
// (mesh.frag, water.frag). Needs shared.glsl and the world position in blocks.
#ifndef CLOUDS_GLSL
#define CLOUDS_GLSL

const float CLOUD_BASE = 200.0;
const float CLOUD_TOP = 292.0;
const float CLOUD_SIGMA = 0.060;           // Optical density per block where the cloud is at full density.
const vec2 CLOUD_WIND = vec2(3.0, 1.2);    // Blocks per second.

float cloudHash(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}

// Smooth value noise, 0 to 1.
float cloudNoise(vec3 x) {
    vec3 i = floor(x);
    vec3 f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    float a = cloudHash(i);
    float b = cloudHash(i + vec3(1.0, 0.0, 0.0));
    float c = cloudHash(i + vec3(0.0, 1.0, 0.0));
    float d = cloudHash(i + vec3(1.0, 1.0, 0.0));
    float e = cloudHash(i + vec3(0.0, 0.0, 1.0));
    float g = cloudHash(i + vec3(1.0, 0.0, 1.0));
    float h = cloudHash(i + vec3(0.0, 1.0, 1.0));
    float k = cloudHash(i + vec3(1.0, 1.0, 1.0));
    return mix(mix(mix(a, b, f.x), mix(c, d, f.x), f.y), mix(mix(e, g, f.x), mix(h, k, f.x), f.y), f.z);
}

// How much of the sky is covered, drifting slowly: 1 is a heavy cover.
float cloudThreshold(float time) {
    return 0.488 + 0.030 * sin(time * 0.0031) + 0.02 * sin(time * 0.0097 + 1.3);
}

// The large patches, 0 to 1.
float cloudPatches(vec2 xz, float time) {
    vec2 q = (xz + CLOUD_WIND * time) * 0.0019;
    return cloudNoise(vec3(q, 1.7)) * 0.56 + cloudNoise(vec3(q * 2.3 + 9.1, 3.1)) * 0.29 + cloudNoise(vec3(q * 5.1 + 2.7, 5.3)) * 0.15;
}

// Density of the cloud at a world position, 0 to 1. detail is the number of octaves of the fine noise
// that carves the edges (1 to 3); the light samples and the shadows use fewer.
float cloudDensity(vec3 p, float time, int detail) {
    float h = (p.y - CLOUD_BASE) / (CLOUD_TOP - CLOUD_BASE);
    if (h <= 0.0 || h >= 1.0)
        return 0.0;
    float threshold = cloudThreshold(time);
    float patches = cloudPatches(p.xz, time);
    float shape = smoothstep(threshold, threshold + 0.17, patches);
    if (shape <= 0.0)
        return 0.0;

    // Flat bottoms and round tops, taller where the patch is strong.
    float height = 0.40 + 0.60 * shape;
    float profile = smoothstep(0.0, 0.12, h) * (1.0 - smoothstep(0.30 * height, height, h));

    vec3 q = vec3(p.x + CLOUD_WIND.x * time, p.y * 1.3, p.z + CLOUD_WIND.y * time) * 0.0165;
    float fine = cloudNoise(q) * 0.60;
    if (detail > 1)
        fine += cloudNoise(q * 2.7 + 5.2) * 0.27;
    if (detail > 2)
        fine += cloudNoise(q * 7.1 + 1.9) * 0.13;
    float weight = detail > 2 ? 1.0 : (detail > 1 ? 0.87 : 0.60);
    fine /= weight;

    float d = shape * profile;
    d -= (1.0 - fine) * (0.26 + 0.50 * h) * (1.0 - 0.35 * shape);
    return clamp(d * 2.6, 0.0, 1.0);
}

float cloudHenyeyGreenstein(float cosTheta, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (12.566371 * pow(1.0 + g2 - 2.0 * g * cosTheta, 1.5));
}

// Where a ray meets the slab: t0 to t1, with t1 <= t0 for a ray that misses it.
vec2 cloudSlab(vec3 ro, vec3 rd) {
    if (abs(rd.y) < 1e-4)
        return (ro.y > CLOUD_BASE && ro.y < CLOUD_TOP) ? vec2(0.0, 4000.0) : vec2(0.0, 0.0);
    float ta = (CLOUD_BASE - ro.y) / rd.y;
    float tb = (CLOUD_TOP - ro.y) / rd.y;
    float t0 = max(min(ta, tb), 0.0);
    float t1 = max(ta, tb);
    return vec2(t0, t1);
}

// The sky seen along a ray from ro (world position in blocks): premultiplied colour in rgb and what
// is left of the light behind the clouds in a. `steps` is the quality: 12 for the sky, fewer for a
// reflection. `lit` turns the sun samples on; without them the shading only follows the height.
vec4 cloudLayer(vec3 ro, vec3 rd, float time, int steps, bool lit, float jitter) {
    // Rays that skim the horizon fade out below (see `level`); they are also the longest ones, so
    // they are not marched at all.
    if (abs(rd.y) <= 0.010)
        return vec4(0.0, 0.0, 0.0, 1.0);
    vec2 slab = cloudSlab(ro, rd);
    float t0 = slab.x;
    float t1 = min(slab.y, t0 + 2600.0);
    if (t1 <= t0 + 0.01)
        return vec4(0.0, 0.0, 0.0, 1.0);

    // Grazing rays cross a long stretch of slab; a step count that fits a ray looking up would turn
    // the far clouds into stripes.
    int count = int(clamp((t1 - t0) / (lit ? 42.0 : 75.0), float(steps), float(steps) * (lit ? 2.5 : 3.0)));
    float stepLength = (t1 - t0) / float(count);
    vec3 sunDir = normalize(uFrame.sunDirection.xyz);
    float cosTheta = dot(rd, sunDir);
    float phase = mix(cloudHenyeyGreenstein(cosTheta, -0.18), cloudHenyeyGreenstein(cosTheta, 0.62), 0.45) * 12.566371;
    vec3 sunRadiance = uFrame.sunColor.rgb * uFrame.sunDirection.w;
    vec3 skyTop = uFrame.ambientSky.rgb;
    vec3 skyBottom = mix(uFrame.ambientGround.rgb, uFrame.skyHorizon.rgb * 1.2, 0.55 * uFrame.skyHorizon.w + 0.15);

    vec3 color = vec3(0.0);
    float transmittance = 1.0;
    for (int i = 0; i < count; ++i) {
        float t = t0 + (float(i) + jitter) * stepLength;
        vec3 p = ro + rd * t;
        float density = cloudDensity(p, time, lit ? 3 : 2);
        if (density <= 0.004)
            continue;

        float h = clamp((p.y - CLOUD_BASE) / (CLOUD_TOP - CLOUD_BASE), 0.0, 1.0);
        float lightDepth = 0.35 + 1.4 * (1.0 - h);
        if (lit) {
            // Three samples towards the light: how much cloud is between this point and the sun.
            float tau = 0.0;
            tau += cloudDensity(p + sunDir * 7.0, time, 1) * 7.0;
            tau += cloudDensity(p + sunDir * 22.0, time, 1) * 15.0;
            tau += cloudDensity(p + sunDir * 55.0, time, 1) * 33.0;
            lightDepth = tau * CLOUD_SIGMA;
        }
        vec3 direct = sunRadiance * (exp(-lightDepth) * phase * 0.20 + exp(-lightDepth * 0.30) * 0.06);
        vec3 ambient = mix(skyBottom, skyTop, h) * 0.36;
        vec3 scattered = direct + ambient;

        float absorbed = 1.0 - exp(-density * CLOUD_SIGMA * stepLength);
        color += transmittance * absorbed * scattered;
        transmittance *= 1.0 - absorbed;
        if (transmittance < 0.015)
            break;
    }

    // Far clouds fade into the haze of the horizon, and are gone before the ray is level: the
    // slab would be sampled at distances the steps can no longer resolve.
    float haze = 1.0 - exp(-t0 * 0.00020);
    color = mix(color, uFrame.skyHorizon.rgb * (1.0 - transmittance), haze);
    transmittance = mix(transmittance, 1.0, haze * 0.75);
    float level = smoothstep(0.010, 0.075, abs(rd.y));
    return vec4(color * level, mix(1.0, transmittance, level));
}

// How much of the sun's light reaches a point in the world: 1 in the open, less in the shadow of a
// cloud. toSun is the unit direction towards the light.
float cloudShadow(vec3 worldPosition, vec3 toSun, float time) {
    if (toSun.y < 0.08 || worldPosition.y > CLOUD_TOP)
        return 1.0;
    float t0 = max((CLOUD_BASE - worldPosition.y) / toSun.y, 0.0);
    float t1 = (CLOUD_TOP - worldPosition.y) / toSun.y;
    float tau = 0.0;
    float stepLength = (t1 - t0) / 3.0;
    for (int i = 0; i < 3; ++i)
        tau += cloudDensity(worldPosition + toSun * (t0 + (float(i) + 0.5) * stepLength), time, 1);
    tau *= stepLength * CLOUD_SIGMA;
    return mix(0.30, 1.0, exp(-tau * 0.9));
}

#endif
