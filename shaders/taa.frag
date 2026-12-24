#version 450
#extension GL_GOOGLE_include_directive : require

#include "effects.glsl"

layout(set = 1, binding = 0) uniform sampler2D tColor;
layout(set = 1, binding = 1) uniform sampler2D tHistory;
layout(set = 1, binding = 3) uniform sampler2D tData;
layout(set = 1, binding = 4) uniform sampler2D tSolidDepth;

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

vec3 compress(vec3 c) {
    return c / (1.0 + luma(c));
}

vec3 expand(vec3 c) {
    return c / max(1.0 - luma(c), 1e-3);
}

vec3 historyTap(vec2 uv) {
    return texture(tHistory, uv).rgb;
}

vec3 sampleHistory(vec2 uv) {
    vec2 size = vec2(textureSize(tHistory, 0));
    vec2 position = uv * size;
    vec2 center = floor(position - 0.5) + 0.5;
    vec2 f = position - center;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 near = (center + w2 / w12) / size;
    vec2 before = (center - 1.0) / size;
    vec2 after = (center + 2.0) / size;

    vec3 result = historyTap(vec2(near.x, before.y)) * (w12.x * w0.y) + historyTap(vec2(before.x, near.y)) * (w0.x * w12.y) +
                  historyTap(near) * (w12.x * w12.y) + historyTap(vec2(after.x, near.y)) * (w3.x * w12.y) +
                  historyTap(vec2(near.x, after.y)) * (w12.x * w3.y);
    float total = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(result / total, vec3(0.0));
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 size = fullSize();
    vec3 current = compress(texelFetch(tColor, p, 0).rgb);

    vec2 uv = (vec2(p) + 0.5) * pc.texelSize;
    float depth = sceneDepth(p);
    bool sky = depth >= SKY_DEPTH;
    vec4 previousClip = pc.reproject * vec4(viewPosition(uv, depth), 1.0);
    vec2 previousUv = previousClip.xy / previousClip.w * 0.5 + 0.5;
    bool usable = (pc.flags & FLAG_HISTORY) != 0u && previousClip.w > 0.0 && all(greaterThanEqual(previousUv, vec2(0.0))) &&
                  all(lessThanEqual(previousUv, vec2(1.0)));
    if (!usable) {
        outColor = vec4(expand(current), 1.0);
        return;
    }

    vec3 lowest = current;
    vec3 highest = current;
    vec3 sum = current;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            if (x == 0 && y == 0)
                continue;
            vec3 neighbour = compress(texelFetch(tColor, clamp(p + ivec2(x, y), ivec2(0), size - 1), 0).rgb);
            lowest = min(lowest, neighbour);
            highest = max(highest, neighbour);
            sum += neighbour;
        }
    }
    vec3 middle = 0.5 * (lowest + highest);
    vec3 extent = 0.5 * (highest - lowest) + 1e-4;

    vec3 history = compress(sampleHistory(previousUv));
    vec3 offset = history - middle;
    vec3 scaled = abs(offset / extent);
    float outside = max(scaled.x, max(scaled.y, scaled.z));
    if (outside > 1.0)
        history = middle + offset / outside;

    bool overWater = depth < texelFetch(tSolidDepth, p, 0).r - 1e-7;
    float still = overWater ? 0.55 : smoothstep(0.05, 0.25, texelFetch(tData, p, 0).a);
    float motion = sky ? 0.85 : still;
    float travel = length((previousUv - uv) / pc.texelSize);
    float weight = pc.historyWeight * mix(0.35, 1.0, motion) * (1.0 - 0.35 * smoothstep(1.0, 12.0, travel));
    outColor = vec4(expand(mix(current, history, weight)), 1.0);
}
