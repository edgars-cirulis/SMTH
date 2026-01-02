#ifndef CAUSTICS_GLSL
#define CAUSTICS_GLSL

float causticLight(vec2 p, float t, float footprint) {
    const vec4 waves[5] = vec4[5](vec4(1.9, 0.7, 0.34, 1.1), vec4(-0.9, 2.1, 0.30, 1.4), vec4(2.6, -1.5, 0.26, -1.7),
                                  vec4(-2.2, -2.4, 0.22, 2.0), vec4(0.6, 3.3, 0.18, -2.3));
    const float phases[5] = float[5](0.0, 1.7, 3.1, 4.4, 5.6);
    float hxx = 0.0;
    float hyy = 0.0;
    float hxy = 0.0;
    for (int i = 0; i < 5; ++i) {
        vec2 k = waves[i].xy;
        float bend = -waves[i].z * sin(dot(k, p) + waves[i].w * t + phases[i]) / dot(k, k);
        hxx += bend * k.x * k.x;
        hyy += bend * k.y * k.y;
        hxy += bend * k.x * k.y;
    }
    float squeeze = (1.0 - hxx) * (1.0 - hyy) - hxy * hxy;
    float intensity = min(0.9 / max(abs(squeeze), 0.22), 4.0);
    float visible = 1.0 - smoothstep(0.25, 0.80, footprint * 3.3);
    return mix(1.0, intensity, visible);
}

#endif
