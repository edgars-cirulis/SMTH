#version 450

#include "shared.glsl"

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNrm;
layout(location = 2) in vec2 inUv;
layout(location = 3) in vec4 inTangent;
layout(location = 4) in vec4 inColor;
layout(location = 5) in uint inTextureTile;
layout(location = 6) in float inVoxelAo;



layout(location = 0) out vec3 vNrm;
layout(location = 1) out vec2 vUv;
layout(location = 2) out vec3 vPosW;
layout(location = 3) out vec4 vTangent;
layout(location = 4) out vec4 vColor;
layout(location = 5) flat out uint vTextureTile;
layout(location = 6) out float vVoxelAo;

void main() {
    uint transformIndex = uint(gl_InstanceIndex);
    mat4 model = uTransforms.models[transformIndex];
    vec4 posW4 = model * vec4(inPos, 1.0);
    vPosW = posW4.xyz;

    mat3 model3 = mat3(model);
    mat3 normalMatrix = transpose(inverse(model3));

    vec3 worldNormal = normalize(normalMatrix * inNrm);
    vec3 worldTangent = normalize(model3 * inTangent.xyz);
    worldTangent = normalize(worldTangent - worldNormal * dot(worldNormal, worldTangent));

    vNrm = worldNormal;
    vUv = inUv;
    vColor = inColor;
    vTextureTile = inTextureTile;
    vVoxelAo = clamp(inVoxelAo, 0.839, 1.0);
    // Keep the tangent basis in world space, matching vNrm and vPosW.
    // A mirrored model transform flips tangent-space handedness.
    vTangent = vec4(worldTangent, inTangent.w * sign(determinant(model3)));
    gl_Position = uCamera.proj * uCamera.view * posW4;
}
