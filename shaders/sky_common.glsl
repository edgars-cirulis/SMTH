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

vec3 sunGlow(vec3 dir, vec3 sunDirection) {
    float sunDot = dot(dir, sunDirection);
    float angle = acos(clamp(sunDot, -1.0, 1.0));
    vec3 tint = mix(vec3(1.0, 0.50, 0.22), vec3(1.0, 0.92, 0.78), smoothstep(0.0, 0.35, sunDirection.y));
    float glow = exp(-angle * 16.0) * 0.40 + exp(-angle * 3.2) * 0.10 + max(sunDot, 0.0) * max(sunDot, 0.0) * 0.015;
    return tint * (glow * smoothstep(-0.07, 0.03, sunDirection.y));
}

vec2 hemisphereUv(vec3 dir) {
    vec2 p = dir.xz / (abs(dir.x) + max(dir.y, 0.0) + abs(dir.z));
    return vec2(p.x + p.y, p.x - p.y) * 0.5 + 0.5;
}

vec3 hemisphereDirection(vec2 uv) {
    vec2 q = uv * 2.0 - 1.0;
    vec2 p = vec2(q.x + q.y, q.x - q.y) * 0.5;
    return normalize(vec3(p.x, 1.0 - abs(p.x) - abs(p.y), p.y));
}

const float SKY_MAP_LAST_LOD = 5.0;

vec3 reflectedSky(vec3 dir, float roughness) {
    vec3 raised = normalize(vec3(dir.x, max(dir.y, 0.012), dir.z));
    vec3 sky = textureLod(tSkyMap, hemisphereUv(raised), sqrt(roughness) * SKY_MAP_LAST_LOD).rgb;
    return mix(sky, uFrame.ambientGround.rgb * 0.35, smoothstep(0.02, -0.30, dir.y));
}

#endif
