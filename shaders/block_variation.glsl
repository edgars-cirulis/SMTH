// Per-block colour variation, so that large flat areas do not look stamped.
#ifndef BLOCK_VARIATION_GLSL
#define BLOCK_VARIATION_GLSL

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

float valueNoise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hashToUnit(hashBlock(ivec3(i, 7)));
    float b = hashToUnit(hashBlock(ivec3(i + vec2(1.0, 0.0), 7)));
    float c = hashToUnit(hashBlock(ivec3(i + vec2(0.0, 1.0), 7)));
    float d = hashToUnit(hashBlock(ivec3(i + vec2(1.0, 1.0), 7)));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// `worldPosition` is in blocks. `faceNormal` points out of the face, so that
// stepping against it lands inside the block the face belongs to.
vec3 blockColorVariation(vec3 worldPosition, vec3 faceNormal, uint tile) {
    ivec3 block = ivec3(floor(worldPosition - faceNormal * 0.5));
    float cell = hashToUnit(hashBlock(block)) - 0.5;
    vec3 tint = vec3(1.0 + cell * 0.10);

    // Grass and leaves also drift in hue over tens of blocks.
    bool grass = tile == 0u || tile == 9u;
    bool leaves = tile == 7u || tile == 14u;
    if (grass || leaves) {
        float broad = valueNoise2(worldPosition.xz * 0.045) - 0.5;
        float fine = valueNoise2(worldPosition.xz * 0.35) - 0.5;
        float shift = broad * 0.55 + fine * 0.20;
        tint *= vec3(1.0 + shift * 0.55, 1.0 + shift * 0.10, 1.0 - shift * 0.60);
    }
    return tint;
}

#endif
