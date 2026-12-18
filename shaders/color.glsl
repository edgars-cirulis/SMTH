// Colour helpers shared by the scene shaders and the post-processing.
#ifndef COLOR_GLSL
#define COLOR_GLSL

vec3 acesTonemap(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// Keep in sync with Engine::Render::underwaterFogColor.
vec3 underwaterFogColor(float dayAmount) {
    return vec3(0.035, 0.17, 0.25) * (0.10 + 0.90 * dayAmount);
}

// The scene is drawn as linear HDR into a 16-bit float target and tone mapped later
// (composite.frag). One absurdly bright sample must not smear over a whole pixel when
// the samples are averaged, nor reach the bloom, so the range is capped.
const float SCENE_MAX = 48.0;
vec3 toScene(vec3 linearColor) {
    return clamp(linearColor, vec3(0.0), vec3(SCENE_MAX));
}

vec3 linearToSrgb(vec3 c) {
    c = clamp(c, vec3(0.0), vec3(1.0));
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

vec3 srgbToLinear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

#endif
