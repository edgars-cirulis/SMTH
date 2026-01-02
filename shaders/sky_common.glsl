#ifndef SKY_COMMON_GLSL
#define SKY_COMMON_GLSL

vec3 skyBaseColor(vec3 dir, vec3 sunDirection) {
    float up = max(dir.y, 0.0);
    vec3 horizon = uFrame.skyHorizon.rgb;
    vec3 zenith = uFrame.skyZenith.rgb;
    vec3 sky = mix(horizon, zenith, pow(clamp(up, 0.0, 1.0), 0.45));

    float twilight = uFrame.skyHorizon.w;
    if (twilight > 0.001) {
        vec2 flatDir = normalize(dir.xz + vec2(1e-5));
        vec2 flatSun = normalize(sunDirection.xz + vec2(1e-5));
        float azimuth = dot(flatDir, flatSun);
        float towardSun = pow(clamp(azimuth * 0.5 + 0.5, 0.0, 1.0), 2.4);
        float away = pow(clamp(0.5 - azimuth * 0.5, 0.0, 1.0), 2.0);
        float low = exp(-up * 4.5) * smoothstep(0.0, 0.07, up);
        float broad = (1.0 - smoothstep(0.0, 0.65, up)) * smoothstep(0.0, 0.07, up);
        sky += vec3(1.10, 0.42, 0.14) * twilight * towardSun * (low * 0.80 + broad * 0.18);
        sky += vec3(0.50, 0.20, 0.30) * twilight * away * low * 0.30;
    }
    return sky;
}

#endif
