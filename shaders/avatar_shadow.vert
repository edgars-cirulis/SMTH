#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "voxel_push.glsl"
#include "avatar_vertex.glsl"

layout(location = 0) in vec4 inRotation;
layout(location = 1) in vec4 inPosition;
layout(location = 2) in vec4 inSize;
layout(location = 3) in uvec4 inTiles;

void main() {
    AvatarCorner corner = avatarCorner(uint(gl_VertexIndex));
    vec3 box = corner.unit * inSize.xyz + (0.5 - corner.unit) * (0.55 * avatarRoundness(inTiles));
    vec3 position = inPosition.xyz + rotateByQuaternion(inRotation, box * inPosition.w);
    gl_Position = pc.shadowViewProj * vec4(position, 1.0);
}
