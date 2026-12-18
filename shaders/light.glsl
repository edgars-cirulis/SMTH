// Voxel light levels from the mesher: x is sky light, y is block light, both
// as a share of level 15.
#ifndef LIGHT_GLSL
#define LIGHT_GLSL

// Brightness of a light level, the curve of Minecraft's light map: level 15 is
// 1.0, 12 is 0.5, 8 is 0.22 and 3 is 0.06.
float lightCurve(float level) {
    return level / (4.0 - 3.0 * level);
}

// Share of the direct sun that survives at a sky light level. Under a roof the
// shadow map already removes it; this also covers what it leaks.
float sunExposure(float skyLevel) {
    return smoothstep(0.55, 0.93, skyLevel);
}

// Light that is everywhere, so that a cave with no light at all can still be read
// on screen. It does not depend on the time of day.
const vec3 CAVE_AMBIENT = vec3(0.016, 0.018, 0.028);

// Warm light of torches and lamps.
const vec3 BLOCK_LIGHT_COLOR = vec3(1.00, 0.72, 0.42);
const float BLOCK_LIGHT_INTENSITY = 1.35;

#endif
