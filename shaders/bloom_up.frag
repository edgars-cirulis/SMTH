#version 450
#extension GL_GOOGLE_include_directive : require

#include "post_push.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

vec3 fetch(vec2 offsetInTexels) {
    return texture(tSource, vUv + offsetInTexels * pc.texelSize).rgb;
}

// A 3x3 tent filter over the smaller level. The pipeline adds the result to the larger
// level that is already in the target.
void main() {
    vec3 a = fetch(vec2(-1.0, 1.0)),  b = fetch(vec2(0.0, 1.0)),  c = fetch(vec2(1.0, 1.0));
    vec3 d = fetch(vec2(-1.0, 0.0)),  e = fetch(vec2(0.0, 0.0)),  f = fetch(vec2(1.0, 0.0));
    vec3 g = fetch(vec2(-1.0, -1.0)), h = fetch(vec2(0.0, -1.0)), i = fetch(vec2(1.0, -1.0));
    vec3 up = e * 4.0 + (b + d + f + h) * 2.0 + (a + c + g + i);
    outColor = vec4(up * (1.0 / 16.0), 0.0);
}
