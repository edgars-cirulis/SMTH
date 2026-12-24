#version 460

layout(location = 0) noperspective in float vAcross;
layout(location = 1) flat in float vHalfWidth;

layout(location = 0) out vec4 outColor;

void main() {
    outColor = vec4(vec3(0.005), 0.9 * clamp(vHalfWidth + 0.5 - abs(vAcross), 0.0, 1.0));
}
