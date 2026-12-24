#ifndef WIND_GLSL
#define WIND_GLSL

#include "noise.glsl"

const float GUST_SCALE = 0.045;
const float GUST_DRIFT = 0.45;

float windGustField(vec2 xz) {
    return valueNoise2(xz * GUST_SCALE - uFrame.windDrift.xy * (GUST_SCALE * GUST_DRIFT));
}

#endif
