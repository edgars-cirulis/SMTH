#version 450
#extension GL_GOOGLE_include_directive : require

#include "color.glsl"
#include "noise.glsl"
#include "post_push.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 hdr = texture(tSource, vUv).rgb;

    if (pc.debugView != 0u) {
        outColor = vec4(clamp(hdr, 0.0, 1.0), 1.0);
        return;
    }

    hdr += texture(tBloom, vUv).rgb * pc.bloomStrength;

    vec3 encoded = linearToSrgb(acesTonemap(hdr)) + (interleavedGradientNoise(gl_FragCoord.xy) - 0.5) / 255.0;
    outColor = vec4(pc.manualSrgb != 0u ? encoded : srgbToLinear(clamp(encoded, 0.0, 1.0)), 1.0);
}
