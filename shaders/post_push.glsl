layout(push_constant) uniform PostPush {
    vec2 texelSize;
    float bloomStrength;
    uint debugView;
    uint manualSrgb;
    float threshold;
    float knee;
    uint prefilter;
} pc;

layout(set = 0, binding = 0) uniform sampler2D tSource;
layout(set = 0, binding = 1) uniform sampler2D tBloom;
