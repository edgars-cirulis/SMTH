#version 450
#extension GL_GOOGLE_include_directive : require

#include "color.glsl"
#include "post_push.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 345.45));
    p += dot(p, p + 34.345);
    return fract(p.x * p.y);
}

void main() {
    vec3 hdr = texture(tSource, vUv).rgb;

    // F8 debug views show raw values.
    if (pc.debugView != 0u) {
        outColor = vec4(clamp(hdr, 0.0, 1.0), 1.0);
        return;
    }

    hdr += texture(tBloom, vUv).rgb * pc.bloomStrength;

    // Darker corners, measured from the centre of the screen.
    vec2 fromCentre = vUv * 2.0 - 1.0;
    float vignette = 1.0 - pc.vignette * smoothstep(0.55, 1.65, length(fromCentre));

    vec3 display = acesTonemap(hdr) * vignette;

    // Smooth gradients show bands in 8 bits. The noise is added in the encoded
    // domain, where one step of the 8-bit output is 1/255 whatever the brightness.
    vec3 encoded = linearToSrgb(display);
    float noise = hash21(gl_FragCoord.xy + fract(pc.time) * 61.0) + hash21(gl_FragCoord.yx + 17.0) - 1.0;
    encoded += noise / 255.0;
    // An sRGB swapchain encodes on write, so give it linear values.
    outColor = vec4(pc.manualSrgb != 0u ? encoded : srgbToLinear(clamp(encoded, 0.0, 1.0)), 1.0);
}
