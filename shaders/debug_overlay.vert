#version 460

layout(location = 0) in vec2 inPosition;
layout(location = 1) in vec4 inColor;

layout(push_constant) uniform DebugOverlayPushConstants {
    vec2 viewportSize;
} pc;

layout(location = 0) out vec4 outColor;

void main()
{
    vec2 ndc = vec2((inPosition.x / pc.viewportSize.x) * 2.0 - 1.0,
                    (inPosition.y / pc.viewportSize.y) * 2.0 - 1.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    outColor = inColor;
}
