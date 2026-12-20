#ifndef AVATAR_MATH_GLSL
#define AVATAR_MATH_GLSL

vec4 conjugate(vec4 q) {
    return vec4(-q.xyz, q.w);
}

vec3 rotateByQuaternion(vec4 q, vec3 v) {
    vec3 t = 2.0 * cross(q.xyz, v);
    return v + q.w * t + cross(q.xyz, t);
}

#endif
