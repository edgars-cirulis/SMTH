#version 450
#extension GL_GOOGLE_include_directive : require

#include "patterns.glsl"

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outSurface;

layout(push_constant) uniform BakePush {
    uint columns;
} pc;

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    ivec2 slot = pixel / PATTERN_PERIOD;
    uint layer = uint(slot.y) * pc.columns + uint(slot.x);
    uint tile = layer / MATERIAL_FACES;
    outColor = vec4(0.0);
    outSurface = vec4(0.0);
    if (tile >= MATERIAL_COUNT)
        discard;

    Cell c;
    c.m = uMaterials.records[tile];
    c.cells = c.m.shape.x;
    c.axis = (layer % MATERIAL_FACES) == FACE_TOP ? 1 : 2;
    c.pid = pixel % PATTERN_PERIOD;
    c.plane = vec2(c.pid) + 0.5;
    c.layer = 5 + c.axis * 100003;
    c.id = c.axis == 1 ? ivec3(c.pid.x, c.layer, c.pid.y) : ivec3(c.pid, c.layer);

    uint pattern = uint(c.m.shape.z + 0.5);
    if (pattern == PATTERN_PLANT)
        return;
    Pattern p = evaluatePattern(c, pattern);
    float coverage = pattern == PATTERN_LEAVES ? step(c.m.shape.w, cellRandom(c.id, 5u)) : shapedAlpha(pattern, c.pid & 15, c.m.shape.w);
    outColor = vec4(p.color, pattern == PATTERN_GRASS_SIDE ? p.tinted : coverage);
    outSurface = vec4(p.roughness, p.metallic, p.glow / GLOW_RANGE, cellDepth(c, pattern));
}
