#ifndef NOISE_GLSL
#define NOISE_GLSL

const mat2 GOLDEN_TURN = mat2(-0.73736888, 0.67549029, -0.67549029, -0.73736888);

uint hashBlock(ivec3 block) {
    uvec3 v = uvec3(block + ivec3(1 << 20));
    uint h = v.x * 0x8da6b343u ^ v.y * 0xd8163841u ^ v.z * 0xcb1ab31fu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

float hashToUnit(uint h) {
    return float(h & 0xffffffu) / 16777215.0;
}

vec4 latticeCorners(vec2 cell) {
    ivec3 i = ivec3(cell, 7);
    return vec4(hashToUnit(hashBlock(i)), hashToUnit(hashBlock(i + ivec3(1, 0, 0))), hashToUnit(hashBlock(i + ivec3(0, 1, 0))),
                hashToUnit(hashBlock(i + ivec3(1, 1, 0))));
}

float valueNoise2(vec2 p) {
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    vec4 v = latticeCorners(floor(p));
    return mix(mix(v.x, v.y, f.x), mix(v.z, v.w, f.x), f.y);
}

vec2 valueNoiseSlope2(vec2 p) {
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    vec2 rate = 6.0 * f * (1.0 - f);
    vec4 v = latticeCorners(floor(p));
    float twist = v.x - v.y - v.z + v.w;
    return rate * (vec2(v.y - v.x, v.z - v.x) + twist * u.yx);
}

float interleavedGradientNoise(vec2 pixel) {
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

#endif
