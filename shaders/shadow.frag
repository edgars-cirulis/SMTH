#version 450
#include "shared.glsl"
layout(location = 0) in vec2 vShadowUv;
void main() {
    if (uMaterial.surfaceParams.w > 0.5) {
        float alpha = uMaterial.baseColorFactor.a * texture(tBaseColor, vShadowUv).a;
        if (alpha < uMaterial.surfaceParams.x) discard;
    }
}
