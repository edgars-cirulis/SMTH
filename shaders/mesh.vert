#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "voxel_push.glsl"
#include "voxel_vertex.glsl"
#include "wind.glsl"

layout(location = 0) in uvec2 inVertex;
layout(location = 1) in vec4 inChunkOffset;

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec2 vUv;
layout(location = 2) centroid out vec3 vPosition;
layout(location = 3) flat out uint vTextureTile;
layout(location = 4) centroid out float vVoxelAo;
layout(location = 5) centroid out vec2 vLight;
layout(location = 6) flat out float vSubmerged;
layout(location = 7) out vec3 vPixelPosition;

uint hashCell(ivec2 cell) {
    uint h = uint(cell.x) * 0x27d4eb2du ^ uint(cell.y) * 0x165667b1u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    return h;
}

vec2 plantBend(vec3 world, uint hash) {
    float time = uFrame.fogRange.w;
    vec2 direction = uFrame.wind.xz;
    float strength = uFrame.wind.w;
    float swell = smoothstep(0.25, 0.80, windGustField(world.xz));
    float lean = (0.018 + 0.105 * strength) * (0.35 + 0.65 * swell);
    float phase = float(hash >> 16) * (6.2831853 / 65536.0);
    float flutter = sin(time * 4.2 + phase) * (0.006 + 0.030 * strength * strength) * (0.5 + 0.5 * swell);
    return direction * lean + vec2(-direction.y, direction.x) * flutter;
}

vec3 plantPosition(VoxelVertex v, vec3 chunkOffset) {
    float cornerX = float(v.corner.x);
    float cornerY = float(v.corner.y);
    vec3 block = vec3(v.position.x - (v.plane == 0u ? cornerX : 1.0 - cornerX), v.position.y - cornerY, v.position.z - cornerX);
    vec3 world = block + chunkOffset + uFrame.worldOrigin.xyz;
    uint hash = hashCell(ivec2(floor(world.xz + 0.5)));
    vec2 jitter = (vec2(float(hash & 255u), float((hash >> 8) & 255u)) / 255.0 - 0.5) * 0.4;
    vec2 bend = vec2(0.0);
    if (v.tile != SUGAR_CANE_TILE)
        bend = plantBend(world, hash);
    else
        jitter = vec2(0.0);
    vec3 position = v.position;
    position.xz += jitter;
    position.xz += bend * cornerY;
    return position;
}

void main() {
    VoxelVertex v = unpackVoxelVertex(inVertex);
    vec3 block = v.plant ? plantPosition(v, inChunkOffset.xyz) : v.position;
    float seal = sealFor(length(v.position + inChunkOffset.xyz - uFrame.cameraPosition.xyz));
    vPosition = (v.plant ? block : sealedPosition(v, seal)) + inChunkOffset.xyz;
    vPixelPosition = vPosition + uFrame.worldOrigin.xyz;
    vNormal = v.normal;
    vUv = v.uv;
    vTextureTile = v.tile;
    vVoxelAo = v.occlusion;
    vLight = v.light;
    vSubmerged = v.waterDepth;
    gl_Position = uFrame.proj * (uFrame.view * vec4(vPosition, 1.0));
}
