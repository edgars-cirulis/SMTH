#version 450
#include "shared.glsl"
layout(location = 0) in vec3 inPos;
layout(location = 2) in vec2 inUv;
layout(location = 0) out vec2 vShadowUv;
layout(push_constant) uniform ShadowPush { mat4 lightViewProj; } pc;
void main() {
    uint transformIndex = uint(gl_InstanceIndex);
    vShadowUv = inUv;
    gl_Position = pc.lightViewProj * uTransforms.models[transformIndex] * vec4(inPos, 1.0);
}
