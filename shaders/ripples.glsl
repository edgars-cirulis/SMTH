#ifndef RIPPLES_GLSL
#define RIPPLES_GLSL

#include "noise.glsl"

vec2 rainRipples(vec2 p, float t, float footprint, float rain) {
    float visible = rain * (1.0 - smoothstep(0.05, 0.18, footprint));
    if (visible <= 0.01)
        return vec2(0.0);
    vec2 slope = vec2(0.0);
    for (int layer = 0; layer < 3; ++layer) {
        vec2 q = p * (1.2 + 0.75 * float(layer)) + float(layer) * 17.3;
        ivec2 cell = ivec2(floor(q));
        vec2 local = fract(q) - 0.5;
        float seed = hashToUnit(hashBlock(ivec3(cell, 31 + layer)));
        float spread = hashToUnit(hashBlock(ivec3(cell, 53 + layer)));
        float clock = t * (0.85 + 0.45 * spread) + seed * 7.0;
        float round_ = floor(clock);
        float age = clock - round_;
        vec2 wander = vec2(fract(seed * 13.7 + round_ * 0.618), fract(spread * 9.1 + round_ * 0.755)) - 0.5;
        float striking = step(fract(seed * 5.3 + round_ * 0.381) * 0.85 + 0.05, visible);
        vec2 d = local - wander * 0.36;
        float r = max(length(d), 1e-3);
        float ring = r - age * 0.40;
        float envelope = (1.0 - age) * (1.0 - age) * exp(-ring * ring * 300.0) * striking;
        slope += d / r * cos(ring * 66.0) * envelope * 0.55;
    }
    return slope * visible;
}

#endif
