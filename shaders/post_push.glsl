// Mirrors Engine::Render::PostPush. Every post-processing shader reads the same block.
layout(push_constant) uniform PostPush {
    vec2 texelSize;      // One texel of the image in binding 0.
    float bloomStrength; // composite: how much of the bloom is added to the scene
    float vignette;      // composite: darkening of the corners, 0 to 1
    uint debugView;      // composite: a debug view skips the tone mapping
    uint manualSrgb;     // composite: the swapchain is UNORM, encode sRGB here
    float time;          // composite: seeds the dithering
    float threshold;     // bloom_down, first level: brightness where the glow starts
    float knee;          // bloom_down, first level: softness of that start
    uint prefilter;      // bloom_down: 1 for the first level
} pc;

layout(set = 0, binding = 0) uniform sampler2D tSource;
layout(set = 0, binding = 1) uniform sampler2D tBloom;  // composite only
