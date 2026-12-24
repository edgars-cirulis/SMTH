#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "noise.glsl"

layout(location = 0) out vec2 vShape;
layout(location = 1) flat out vec3 vDrop;
layout(location = 2) flat out float vDistance;

const float SPLASH_RANGE = 12.0;
const float CEILING_COLUMNS = 64.0;
const float CEILING_RANGE = 320.0;
const float CEILING_FLOOR = -64.0;

void main() {
    const vec2 corners[6] = vec2[6](vec2(-1.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(-1.0, 0.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));
    vec2 corner = corners[gl_VertexIndex];
    float own = hashToUnit(hashBlock(ivec3(gl_InstanceIndex, 5, 91)));
    float clock = uFrame.fogRange.w * (3.0 + 1.6 * own) + own * 31.0;
    int turn = int(floor(clock));
    float age = clock - float(turn);
    vec2 spot = vec2(hashToUnit(hashBlock(ivec3(gl_InstanceIndex, turn, 17))), hashToUnit(hashBlock(ivec3(gl_InstanceIndex, turn, 29))));

    vec3 camera = uFrame.cameraPosition.xyz + uFrame.worldOrigin.xyz;
    vec2 ahead = -vec2(uFrame.view[0][2], uFrame.view[2][2]);
    vec2 center = camera.xz + ahead * (SPLASH_RANGE * 0.55);
    vec2 column = center + (spot * 2.0 - 1.0) * SPLASH_RANGE;
    float ground = textureLod(tCeiling, (floor(column) + 0.5) / CEILING_COLUMNS, 0.0).r * CEILING_RANGE + CEILING_FLOOR;
    vec3 position = vec3(column.x, ground, column.y) - uFrame.worldOrigin.xyz;

    vec3 toCamera = uFrame.cameraPosition.xyz - position;
    float away = length(toCamera);
    vec3 side = normalize(cross(vec3(0.0, 1.0, 0.0), toCamera));
    float size = (0.040 + 0.040 * own) * (0.45 + 0.55 * sqrt(age));
    float shown = step(abs(toCamera.y), 14.0) * (1.0 - smoothstep(SPLASH_RANGE, SPLASH_RANGE * 1.5, away)) * (1.0 - uFrame.fogColor.w);
    position += side * (corner.x * size * 1.3) + vec3(0.0, corner.y * size * 1.5 + 0.004, 0.0);

    vShape = corner;
    vDrop = vec3(age, own, shown);
    vDistance = away;
    gl_Position = shown > 0.01 ? uFrame.proj * (uFrame.view * vec4(position, 1.0)) : vec4(2.0, 2.0, 2.0, 1.0);
}
