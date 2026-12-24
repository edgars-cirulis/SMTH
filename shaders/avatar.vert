#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "avatar_vertex.glsl"

layout(location = 0) in vec4 inRotation;
layout(location = 1) in vec4 inPosition;
layout(location = 2) in vec4 inSize;
layout(location = 3) in vec4 inBase;
layout(location = 4) in uvec4 inTiles;

layout(location = 0) flat out vec3 vNormal;
layout(location = 2) centroid out vec3 vPosition;
layout(location = 3) flat out uint vTextureTile;
layout(location = 5) flat out vec2 vLight;
layout(location = 8) centroid out vec3 vLocalPosition;
layout(location = 9) flat out vec3 vLocalNormal;
layout(location = 10) flat out vec4 vRotation;
layout(location = 11) flat out vec4 vTint;

void main() {
    AvatarCorner corner = avatarCorner(uint(gl_VertexIndex));
    vec3 box = corner.unit * inSize.xyz;
    vPosition = inPosition.xyz + rotateByQuaternion(inRotation, box * inPosition.w);
    vLocalPosition = box * (1.0 / 16.0) + inBase.xyz;
    vLocalNormal = corner.normal;
    vNormal = rotateByQuaternion(inRotation, corner.normal);
    vTextureTile = avatarTile(inTiles, corner.face);
    vLight = vec2(inSize.w, inBase.w);
    vRotation = inRotation;
    vTint = unpackUnorm4x8(inTiles.z);
    gl_Position = uFrame.proj * (uFrame.view * vec4(vPosition, 1.0));
}
