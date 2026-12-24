#ifndef VOXEL_VERTEX_GLSL
#define VOXEL_VERTEX_GLSL

#include "plant_tile.glsl"

const float AO_LEVELS[4] = float[4](1.0, 244.0 / 255.0, 228.0 / 255.0, 214.0 / 255.0);

struct VoxelVertex {
    vec3 position;
    vec3 normal;
    vec2 uv;
    uint tile;
    float occlusion;
    vec2 light;
    float waterDepth;
    uint axis;
    uvec2 corner;
    bool plant;
    uint plane;
};

VoxelVertex unpackVoxelVertex(uvec2 bits) {
    VoxelVertex v;
    v.position = vec3(float(bits.x & 31u) + float((bits.y >> 22) & 15u) * (1.0 / 16.0),
                      float((bits.x >> 5) & 31u) + float((bits.x >> 26) & 15u) * (1.0 / 16.0),
                      float((bits.x >> 10) & 31u) + float((bits.y >> 26) & 15u) * (1.0 / 16.0));
    uint axis = (bits.x >> 15) & 3u;
    v.normal = vec3(0.0);
    v.normal[axis] = ((bits.x >> 17) & 1u) != 0u ? -1.0 : 1.0;
    v.tile = (bits.x >> 18) & 255u;
    float facing = v.normal[axis];
    v.uv = axis == 0u ? vec2(-facing * v.position.z, -v.position.y)
                      : (axis == 1u ? vec2(facing * v.position.z, -v.position.x) : vec2(facing * v.position.x, -v.position.y));
    v.light = vec2(float(bits.y & 255u), float((bits.y >> 8) & 255u)) / 255.0;
    v.occlusion = AO_LEVELS[(bits.y >> 16) & 3u];
    v.waterDepth = float((bits.y >> 18) & 15u);
    v.axis = axis;
    v.corner = uvec2(bits.x >> 30 & 1u, bits.x >> 31);
    v.plant = isPlantTile(v.tile);
    v.plane = (bits.x >> 17) & 1u;
    if (v.plant) {
        v.normal = vec3(0.0, 1.0, 0.0);
        v.uv = vec2(float(v.corner.x), -float(v.corner.y));
    }
    return v;
}

const float QUAD_SEAL_SHADOW = 0.005;
const float QUAD_SEAL_MIN = 0.0003;
const float QUAD_SEAL_MAX = 0.012;
const float QUAD_SEAL_PER_BLOCK = 1.2e-4;

float sealFor(float distance) {
    return clamp(distance * QUAD_SEAL_PER_BLOCK, QUAD_SEAL_MIN, QUAD_SEAL_MAX);
}

vec3 sealedPosition(VoxelVertex v, float seal) {
    vec3 p = v.position;
    if (v.plant)
        return p;
    uint u = (v.axis + 1u) % 3u;
    uint w = (v.axis + 2u) % 3u;
    p[u] += v.corner.x != 0u ? seal : -seal;
    p[w] += v.corner.y != 0u ? seal : -seal;
    return p;
}

#endif
