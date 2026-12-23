#version 450
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_control_flow_attributes : require

#include "materials.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 1) flat in uint vTextureTile;
layout(location = 2) in vec3 vWorld;
layout(location = 3) flat in vec3 vNormal;

void main() {
    float footprint = max(length(dFdx(vWorld)), length(dFdy(vWorld)));
    if (materialCoverage(vTextureTile, vWorld, vNormal, vUv, footprint) < 0.5)
        discard;
}
