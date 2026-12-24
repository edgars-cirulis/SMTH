#ifndef CAMERA_RAY_GLSL
#define CAMERA_RAY_GLSL

vec3 viewRay(vec2 uv) {
    vec2 ndc = uv * 2.0 - 1.0;
    return vec3((ndc.x + uFrame.proj[2][0]) / uFrame.proj[0][0], (ndc.y + uFrame.proj[2][1]) / uFrame.proj[1][1], -1.0);
}

vec3 viewToWorld(vec3 v) {
    return v * mat3(uFrame.view);
}

vec3 worldToView(vec3 v) {
    return mat3(uFrame.view) * v;
}

float viewDistance(float depth) {
    return uFrame.proj[3][2] / (depth + uFrame.proj[2][2]);
}

vec2 projectToScreen(vec3 q) {
    return vec2((uFrame.proj[0][0] * q.x + uFrame.proj[2][0] * q.z) / -q.z, (uFrame.proj[1][1] * q.y + uFrame.proj[2][1] * q.z) / -q.z) * 0.5 +
           0.5;
}

#endif
