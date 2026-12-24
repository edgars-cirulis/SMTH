#ifndef AVATAR_VERTEX_GLSL
#define AVATAR_VERTEX_GLSL

#include "avatar_math.glsl"

struct AvatarCorner {
    vec3 unit;
    vec3 normal;
    uint face;
};

AvatarCorner avatarCorner(uint vertexIndex) {
    const uint quad[6] = uint[6](0u, 1u, 2u, 2u, 1u, 3u);
    uint face = vertexIndex / 6u;
    uint q = quad[vertexIndex % 6u];
    uint axis = face >> 1u;
    float side = float(face & 1u);
    uint first = (axis + 1u) % 3u;
    uint second = (axis + 2u) % 3u;
    AvatarCorner c;
    c.unit = vec3(0.0);
    c.unit[axis] = side;
    c.unit[first] = float(q & 1u);
    c.unit[second] = float(q >> 1u);
    c.normal = vec3(0.0);
    c.normal[axis] = side > 0.5 ? 1.0 : -1.0;
    c.face = face;
    return c;
}

float avatarRoundness(uvec4 tiles) {
    return float(tiles.w & 255u) / 16.0;
}

float avatarDetail(uvec4 tiles) {
    uint detail = (tiles.w >> 8u) & 255u;
    return detail == 0u ? 1.0 : float(detail) / 16.0;
}

float avatarDepthScale(uvec4 tiles) {
    return (tiles.w & 65536u) != 0u ? 0.5 : 1.0;
}

uint avatarTile(uvec4 tiles, uint face) {
    uint bits = face < 4u ? tiles.x : tiles.y;
    return (bits >> (8u * (face & 3u))) & 255u;
}

#endif
