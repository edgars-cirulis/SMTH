#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "voxel_push.glsl"
#include "voxel_vertex.glsl"

layout(location = 0) in uvec2 inVertex;
layout(location = 1) in vec4 inChunkOffset;

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec2 vUv;
layout(location = 2) centroid out vec3 vPosition;
layout(location = 3) out vec3 vTangent;
layout(location = 4) flat out uint vTextureTile;
layout(location = 5) centroid out float vVoxelAo;
layout(location = 6) centroid out vec2 vLight;
layout(location = 7) flat out float vSubmerged;
layout(location = 8) centroid out vec2 vUvInside;

uint hashCell(ivec2 cell) {
    uint h = uint(cell.x) * 0x27d4eb2du ^ uint(cell.y) * 0x165667b1u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    return h;
}

const uint SUGAR_CANE_TILE = 81u;

vec3 plantPosition(VoxelVertex v, vec3 chunkOffset) {
    float cornerX = float(v.corner.x);
    float cornerY = float(v.corner.y);
    vec3 block = vec3(v.position.x - (v.plane == 0u ? cornerX : 1.0 - cornerX), v.position.y - cornerY, v.position.z - cornerX);
    vec3 world = block + chunkOffset + uFrame.worldOrigin.xyz;
    uint hash = hashCell(ivec2(floor(world.xz + 0.5)));
    vec2 jitter = (vec2(float(hash & 255u), float((hash >> 8) & 255u)) / 255.0 - 0.5) * 0.4;
    float wind = 0.0;
    float time = uFrame.fogRange.w;
    wind = sin(time * 1.6 + world.x * 0.35 + world.z * 0.22) * 0.045 + sin(time * 2.9 + world.x * 0.9 - world.z * 0.7) * 0.015;
    if (v.tile == SUGAR_CANE_TILE) {
        jitter = vec2(0.0);
        wind = 0.0;
    }
    vec3 position = v.position;
    position.xz += jitter;
    position.xz += vec2(wind, wind * 0.6) * cornerY;
    return position;
}

void main() {
    VoxelVertex v = unpackVoxelVertex(inVertex);
    vec3 block = v.plant ? plantPosition(v, inChunkOffset.xyz) : v.position;
    float seal = sealFor(length(v.position + inChunkOffset.xyz - uFrame.cameraPosition.xyz));
    vPosition = (v.plant ? block : sealedPosition(v, seal)) + inChunkOffset.xyz;
    vNormal = v.normal;
    vec3 helper = abs(v.normal.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vTangent = normalize(cross(helper, v.normal));
    vUv = v.uv;
    vUvInside = v.uv;
    vTextureTile = v.tile;
    vVoxelAo = v.occlusion;
    vLight = v.light;
    vSubmerged = v.waterDepth;
    gl_Position = uFrame.proj * uFrame.view * vec4(vPosition, 1.0);
}
