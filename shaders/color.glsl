// Output transform shared by the sky and the voxels.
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

// An sRGB swapchain encodes on write; only UNORM ones need it done here.
vec3 toSwapchain(vec3 linearColor, bool manualSrgb) {
    vec3 color = acesTonemap(linearColor);
    return manualSrgb ? pow(max(color, vec3(0.0)), vec3(1.0 / 2.2)) : color;
}

#endif
