#version 460

layout(location = 0) in vec4 inPosition;
layout(location = 1) in vec4 inColor;
layout(location = 2) in vec4 inShape;

layout(push_constant) uniform OverlayPush {
    vec2 viewport;
    uint manualSrgb;
} pc;

layout(location = 0) out vec4 vColor;
layout(location = 1) out vec2 vCoord;
layout(location = 2) flat out vec4 vShape;

void main() {
    gl_Position = vec4(inPosition.xy / pc.viewport * 2.0 - 1.0, 0.0, 1.0);
    vColor = inColor;
    vCoord = inPosition.zw;
    vShape = inShape;
}
