#version 460

layout(location = 0) in vec2 vFace;
layout(location = 1) flat in float vProgress;
layout(location = 2) flat in float vSeed;

layout(location = 0) out vec4 outColor;

vec2 scatter(vec2 cell) {
    vec3 p = fract(vec3(cell.xyx) * vec3(0.1031, 0.1030, 0.0973) + vSeed * 0.013);
    p += dot(p, p.yzx + 33.33);
    return fract((p.xx + p.yz) * p.zy);
}

float splitDistance(vec2 point) {
    vec2 cell = floor(point);
    vec2 inside = fract(point);
    vec2 nearest = vec2(0.0);
    float best = 8.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) {
            vec2 offset = vec2(x, y) + scatter(cell + vec2(x, y)) - inside;
            float d = dot(offset, offset);
            if (d < best) {
                best = d;
                nearest = offset;
            }
        }
    float edge = 8.0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            vec2 offset = vec2(x, y) + scatter(cell + vec2(x, y)) - inside;
            vec2 between = offset - nearest;
            if (dot(between, between) > 1e-4)
                edge = min(edge, dot(0.5 * (nearest + offset), normalize(between)));
        }
    return edge;
}

void main() {
    vec2 bend = 0.012 * vec2(sin(vFace.y * 41.0 + vSeed), sin(vFace.x * 37.0 + vSeed * 1.7));
    float coarse = splitDistance((vFace + bend) * 3.0 + vSeed) / 3.0;
    float fine = splitDistance((vFace + bend) * 7.0 + vSeed * 2.0) / 7.0;
    float reach = length(vFace - 0.5) * 1.25 + 0.22 * scatter(floor(vFace * 5.0)).x;
    float grown = smoothstep(0.0, 0.25, vProgress * 1.35 - reach);
    float grownFine = smoothstep(0.0, 0.25, vProgress * 1.35 - 0.45 - reach);
    float width = 0.004 + 0.007 * vProgress;
    float blur = fwidth(vFace.x) + fwidth(vFace.y);
    float line = (1.0 - smoothstep(width, width + 0.002 + blur, coarse)) * grown;
    line = max(line, 0.8 * (1.0 - smoothstep(0.5 * width, 0.5 * width + 0.002 + blur, fine)) * grownFine);
    outColor = vec4(vec3(0.004), clamp(line * 0.85 + 0.10 * vProgress, 0.0, 0.9));
}
