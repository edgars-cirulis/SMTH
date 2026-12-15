#version 450
#include "shared.glsl"
layout(location = 0) in vec2 vUv;
void main() {
    // OPAQUE passes unconditionally; MASK uses the same base-colour alpha
    // cutoff as the material colour pass. BLEND geometry is excluded by CPU draw selection.
    if (uMaterial.surfaceParams.w > 0.5 && uMaterial.surfaceParams.w < 1.5) {
        float alpha = uMaterial.baseColorFactor.a * texture(tBaseColor, vUv).a;
        if (alpha < uMaterial.surfaceParams.x) discard;
    }
}
