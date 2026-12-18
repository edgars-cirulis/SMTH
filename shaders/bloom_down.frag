#version 450
#extension GL_GOOGLE_include_directive : require

#include "post_push.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

vec3 fetch(vec2 offsetInTexels) {
    return texture(tSource, vUv + offsetInTexels * pc.texelSize).rgb;
}

float luma(vec3 c) {
    return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

// Keeps what is brighter than the threshold, fading in over the knee.
vec3 brightPart(vec3 c) {
    float brightness = max(c.r, max(c.g, c.b));
    float soft = clamp(brightness - pc.threshold + pc.knee, 0.0, 2.0 * pc.knee);
    soft = soft * soft / (4.0 * pc.knee + 1e-4);
    float contribution = max(soft, brightness - pc.threshold) / max(brightness, 1e-4);
    return c * contribution;
}

void main() {
    // 13 taps around the texel, as in "Next Generation Post Processing in Call of Duty".
    vec3 a = fetch(vec2(-2.0, 2.0)),  b = fetch(vec2(0.0, 2.0)),  c = fetch(vec2(2.0, 2.0));
    vec3 d = fetch(vec2(-2.0, 0.0)),  e = fetch(vec2(0.0, 0.0)),  f = fetch(vec2(2.0, 0.0));
    vec3 g = fetch(vec2(-2.0, -2.0)), h = fetch(vec2(0.0, -2.0)), i = fetch(vec2(2.0, -2.0));
    vec3 j = fetch(vec2(-1.0, 1.0)),  k = fetch(vec2(1.0, 1.0));
    vec3 l = fetch(vec2(-1.0, -1.0)), m = fetch(vec2(1.0, -1.0));

    vec3 result;
    if (pc.prefilter != 0u) {
        // Five overlapping groups, each weighted by 1 / (1 + brightness): one blinding
        // pixel (the sun, a glint) would otherwise flicker as the camera moves.
        vec3 g0 = (a + b + d + e) * 0.25;
        vec3 g1 = (b + c + e + f) * 0.25;
        vec3 g2 = (d + e + g + h) * 0.25;
        vec3 g3 = (e + f + h + i) * 0.25;
        vec3 g4 = (j + k + l + m) * 0.25;
        float w0 = 0.125 / (1.0 + luma(g0)), w1 = 0.125 / (1.0 + luma(g1));
        float w2 = 0.125 / (1.0 + luma(g2)), w3 = 0.125 / (1.0 + luma(g3));
        float w4 = 0.5 / (1.0 + luma(g4));
        result = (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / (w0 + w1 + w2 + w3 + w4);
        result = brightPart(result);
    } else {
        result = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
    }

    // A NaN or infinity would spread over the whole chain.
    if (any(isnan(result)) || any(isinf(result)))
        result = vec3(0.0);
    outColor = vec4(min(result, vec3(64.0)), 1.0);
}
