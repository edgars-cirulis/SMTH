#version 460
#extension GL_GOOGLE_include_directive : require

#include "avatar_vertex.glsl"

layout(push_constant) uniform OutlinePush {
    mat4 viewProj;
    vec4 block;
    vec4 camera;
    vec2 viewport;
    vec2 unused;
    vec4 size;
} pc;

const float kOutside = 0.002;

layout(location = 0) out vec2 vFace;
layout(location = 1) flat out float vProgress;
layout(location = 2) flat out float vSeed;

void main() {
    AvatarCorner corner = avatarCorner(uint(gl_VertexIndex));
    vec3 local = corner.unit * pc.size.xyz;
    vec3 position = pc.block.xyz + local + (corner.unit * 2.0 - 1.0) * kOutside;
    uint axis = corner.face >> 1u;
    vFace = vec2(local[(axis + 1u) % 3u], local[(axis + 2u) % 3u]);
    vProgress = pc.size.w;
    vSeed = float(corner.face) * 7.31 + fract(dot(floor(pc.block.xyz), vec3(0.37, 0.71, 0.53))) * 31.0;
    gl_Position = pc.viewProj * vec4(position, 1.0);
}
