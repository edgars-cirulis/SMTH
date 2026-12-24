#ifndef RAIN_LIGHT_GLSL
#define RAIN_LIGHT_GLSL

vec3 rainLight() {
    vec3 sky = uFrame.ambientSky.rgb * 0.5 + uFrame.skyHorizon.rgb * 0.55;
    return sky + uFrame.sunColor.rgb * uFrame.sunDirection.w * 0.035 + vec3(0.55, 0.65, 0.85) * uFrame.storm.w;
}

#endif
