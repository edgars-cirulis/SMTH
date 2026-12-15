#version 450
#include "shared.glsl"
layout(location = 0) in vec3 inPos;
layout(location = 2) in vec2 inUv;
layout(location = 5) in uint inTextureTile;
layout(location = 0) out vec2 vUv;
layout(location = 5) flat out uint vTextureTile;
void main() {
    uint transformIndex = uint(gl_InstanceIndex);
    vUv = inUv;
    vTextureTile = inTextureTile;
    vec4 worldPosition = uTransforms.models[transformIndex] * vec4(inPos, 1.0);
    gl_Position = uCamera.proj * uCamera.view * worldPosition;
}
