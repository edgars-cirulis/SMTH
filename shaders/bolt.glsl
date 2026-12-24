#ifndef BOLT_GLSL
#define BOLT_GLSL

#include "clouds.glsl"

const int BOLT_SEGMENTS = 10;
const int BRANCH_SEGMENTS = 3;
const vec3 BOLT_COLOR = vec3(0.80, 0.88, 1.0);

float boltRandom(float seed, int index) {
    uint h = floatBitsToUint(seed) * 747796405u + uint(index) * 2891336453u + 1013904223u;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return float(h & 0xffffffu) * (1.0 / 16777216.0);
}

float boltDistance(vec3 dir, vec3 a, vec3 b, out float along) {
    vec3 d = b - a;
    float dd = dot(d, d);
    float dn = dot(d, dir);
    float an = dot(a, dir);
    float denominator = dd - dn * dn;
    float s = denominator > 1e-4 ? clamp((dn * an - dot(a, d)) / denominator, 0.0, 1.0) : 0.0;
    vec3 q = a + d * s;
    along = dot(q, dir);
    if (along <= 1.0)
        return 1e3;
    return length(q - dir * along) / along;
}

vec3 strikeBolt(vec4 strike, float seed, vec3 dir, float pixelAngle) {
    float envelope = strike.w;
    if (envelope <= 0.01)
        return vec3(0.0);
    vec3 base = strike.xyz;
    float top = CLOUD_BASE + 25.0 - uFrame.cameraPosition.y;
    float height = top - base.y;
    if (height < 30.0)
        return vec3(0.0);

    vec3 middle = base + vec3(0.0, 0.5 * height, 0.0);
    float middleDistance = max(length(middle), 1.0);
    float reach = (0.5 * height + 90.0) / middleDistance;
    if (dot(dir, middle / middleDistance) < cos(min(reach + 0.05, 3.0)))
        return vec3(0.0);

    float segment = height / float(BOLT_SEGMENTS);
    vec3 previous = base;
    vec2 offset = vec2(0.0);
    float channel = 1e3;
    float limb = 1e3;
    float channelAlong = 200.0;
    for (int i = 1; i <= BOLT_SEGMENTS; ++i) {
        offset += (vec2(boltRandom(seed, i), boltRandom(seed, i + 40)) - 0.5) * (segment * 0.8);
        vec3 next = vec3(base.x + offset.x, base.y + segment * float(i), base.z + offset.y);
        float along;
        float d = boltDistance(dir, previous, next, along);
        if (d < channel) {
            channel = d;
            channelAlong = along;
        }
        if (i == 3 || i == 5 || i == 7) {
            float angle = boltRandom(seed, i + 80) * 6.2831853;
            vec2 outward = vec2(cos(angle), sin(angle)) * (segment * 0.8);
            vec3 from = next;
            for (int j = 0; j < BRANCH_SEGMENTS; ++j) {
                vec2 wander = (vec2(boltRandom(seed, i * 7 + j), boltRandom(seed, i * 11 + j + 120)) - 0.5) * (segment * 0.7);
                vec3 to = from + vec3(outward.x + wander.x, -0.45 * segment, outward.y + wander.y);
                to.y = max(to.y, base.y + 2.0);
                float branchAlong;
                limb = min(limb, boltDistance(dir, from, to, branchAlong));
                from = to;
            }
        }
        previous = next;
    }

    float width = max(pixelAngle * 0.9, 0.35 / channelAlong);
    float core = exp(-0.5 * (channel / width) * (channel / width));
    float side = 0.45 * exp(-0.5 * (limb / (width * 0.8)) * (limb / (width * 0.8)));
    float halo = 0.16 * exp(-channel / (width * 9.0)) + 0.05 * exp(-limb / (width * 7.0));
    float haze = exp(-channelAlong / 2600.0);
    return BOLT_COLOR * (envelope * haze * (11.0 * core + 5.0 * side + 2.0 * halo));
}

vec3 lightningBolts(vec3 dir, float pixelAngle) {
    vec3 color = strikeBolt(uFrame.strikeA, uFrame.strikeInfo.x, dir, pixelAngle);
    color += strikeBolt(uFrame.strikeB, uFrame.strikeInfo.y, dir, pixelAngle);
    return color;
}

#endif
