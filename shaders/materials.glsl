#ifndef MATERIALS_GLSL
#define MATERIALS_GLSL

#include "material_records.glsl"
#include "shared.glsl"
#include "detail_kinds.glsl"

layout(set = 1, binding = 1) uniform sampler2DArray tMaterialColor;
layout(set = 1, binding = 2) uniform sampler2DArray tMaterialSurface;
layout(set = 1, binding = 3) uniform sampler2DArray tMaterialDetail;

const int MATERIAL_TEXELS = 128;
const int BLOCK_CELLS = 16;
const float CELLS = 16.0;
const float RELIEF_CELLS = 0.2 * CELLS;

struct Surface {
    vec3 albedo;
    float roughness;
    float metallic;
    float glow;
    float occlusion;
    float alpha;
    vec3 normal;
    uint flags;
    float selfShadow;
    float depth;
    float pools;
};

struct FaceFrame {
    int axis;
    vec2 plane;
    ivec2 cell;
    ivec2 shift;
    float layer;
};

struct FaceSpan {
    vec2 dx;
    vec2 dy;
    float wide;
    float narrow;
};

vec2 onPlane(int axis, vec3 v) {
    return axis == 0 ? v.zy : (axis == 1 ? v.xz : v.xy);
}

int faceAxis(vec3 normal) {
    vec3 an = abs(normal);
    return an.x > 0.5 ? 0 : (an.y > 0.5 ? 1 : 2);
}

FaceFrame faceFrame(uint tile, vec3 position, vec3 normal) {
    FaceFrame f;
    f.axis = faceAxis(normal);
    f.plane = onPlane(f.axis, position) * CELLS;
    f.cell = ivec2(floor(f.plane));
#ifdef AVATAR
    f.shift = ivec2(0);
#else
    float along = position[f.axis] + uFrame.worldOrigin[f.axis] - 0.5 * normal[f.axis];
    uint slice = cellHash(ivec3(int(floor(along)), f.axis, 11), 83u);
    f.shift = ivec2(int(slice & 7u), int((slice >> 3) & 7u)) * BLOCK_CELLS;
#endif
    f.layer = float(tile * MATERIAL_FACES + (f.axis == 1 ? FACE_TOP : FACE_SIDE));
    return f;
}

FaceSpan faceSpan(int axis, vec3 dx, vec3 dy) {
    FaceSpan s;
    s.dx = onPlane(axis, dx) * CELLS;
    s.dy = onPlane(axis, dy) * CELLS;
    float a = length(s.dx);
    float b = length(s.dy);
    s.wide = max(a, b);
    s.narrow = min(max(abs(s.dx.x * s.dy.y - s.dx.y * s.dy.x) / max(s.wide, 1e-6), 1e-6), s.wide);
    return s;
}

vec2 crisp(vec2 p, float footprint) {
    vec2 seam = floor(p + 0.5);
    return seam + clamp((p - seam) / clamp(footprint, 1e-4, 1.0), -0.5, 0.5);
}

vec3 materialCoordinate(FaceFrame f, vec2 plane) {
    return vec3((plane + vec2(f.shift)) / float(MATERIAL_TEXELS), f.layer);
}

float cellTop(FaceFrame f, ivec2 cell) {
    ivec2 low = f.cell - (f.cell & (BLOCK_CELLS - 1));
    ivec2 inside = clamp(cell, low, low + (BLOCK_CELLS - 1));
    return texelFetch(tMaterialSurface, ivec3((inside + f.shift) & (MATERIAL_TEXELS - 1), int(f.layer)), 0).a;
}

uint spritePixel(uint sprite, ivec2 pixel) {
    uint index = uint(pixel.y * SPRITE_SIZE + pixel.x);
    uint word = index >> 3u;
    uvec4 vector = uMaterials.sprites[sprite * SPRITE_VECTORS + (word >> 2u)];
    return (vector[word & 3u] >> ((index & 7u) * 4u)) & 15u;
}

float plantCoverage(MaterialRecord m, uint tile, vec2 uv, out uint pixelValue, out ivec2 pixel) {
    vec2 texel = vec2(uv.x, -uv.y) * float(SPRITE_SIZE);
    const ivec2 limit = ivec2(SPRITE_SIZE - 1);
    uint sprite = tile - FIRST_PLANT_TILE;
    pixel = clamp(ivec2(floor(texel)), ivec2(0), limit);
    pixelValue = spritePixel(sprite, pixel);
    float exact = pixelValue > 0u ? 1.0 : 0.0;
    float spread = max(length(dFdx(texel)), length(dFdy(texel)));
    if (spread < 0.6)
        return exact;
    float reach = 0.25 * min(spread, 3.0);
    float covered = 0.0;
    for (int i = 0; i < 4; ++i) {
        vec2 offset = vec2((i & 1) == 0 ? -reach : reach, (i & 2) == 0 ? -reach : reach);
        ivec2 tap = clamp(ivec2(floor(texel + offset)), ivec2(0), limit);
        uint value = spritePixel(sprite, tap);
        covered += value > 0u ? 0.25 : 0.0;
        if (pixelValue == 0u && value > 0u) {
            pixelValue = value;
            pixel = tap;
        }
    }
    float filtered = mix(exact, covered, smoothstep(0.6, 1.0, spread));
    return mix(filtered, m.shape.w, smoothstep(3.0, 6.0, spread));
}

float wholeLeaves(float coverage, float wide) {
    return mix(1.0, coverage, 1.0 - smoothstep(0.35, 0.70, wide));
}

float materialCoverage(uint tile, vec3 position, vec3 normal, vec2 uv) {
    MaterialRecord m = uMaterials.records[tile];
    uint pattern = uint(m.shape.z + 0.5);
    if (pattern == PATTERN_PLANT) {
        uint value;
        ivec2 pixel;
        return plantCoverage(m, tile, uv, value, pixel);
    }
    FaceFrame f = faceFrame(tile, position, normal);
    FaceSpan span = faceSpan(f.axis, dFdx(position), dFdy(position));
    float coverage = textureLod(tMaterialColor, materialCoordinate(f, f.plane), max(log2(span.wide), 0.0)).a;
    return pattern == PATTERN_LEAVES ? wholeLeaves(coverage, span.wide) : coverage;
}

float holdsPuddles(uint pattern, float layout_) {
    switch (pattern) {
        case PATTERN_SPECKLE:
        case PATTERN_COBBLE:
        case PATTERN_PANEL:
        case PATTERN_ORE:
        case PATTERN_STRATA:
            return 1.0;
        case PATTERN_BRICK:
            return int(layout_ + 0.001) == BRICK_SHINGLES ? 0.0 : 1.0;
        case PATTERN_TURF:
            return 0.6;
        default:
            return 0.0;
    }
}

Surface plantSurface(MaterialRecord m, uint tile, vec3 normal, vec2 uv, vec3 foliageTint) {
    uint value;
    ivec2 pixel;
    float alpha = plantCoverage(m, tile, uv, value, pixel);
    vec3 color = value == 1u ? m.base0.rgb : (value == 2u ? m.base1.rgb : (value == 3u ? m.accent.rgb : m.detail.rgb));
    if (value <= 2u)
        color *= foliageTint;
    float height = -uv.y;
    color *= mix(0.62, 1.08, smoothstep(0.0, 0.7, height));
    color = jitterLuma(color, 0.14, cellRandom(ivec3(pixel, int(tile)), 1u));
    Surface s;
    s.albedo = color;
    s.roughness = m.base0.a;
    s.metallic = 0.0;
    s.glow = 0.0;
    s.occlusion = 1.0;
    s.alpha = alpha;
    s.normal = normal;
    s.flags = uint(m.extra.y + 0.5);
    s.selfShadow = 1.0;
    s.depth = 0.5;
    s.pools = 0.0;
    return s;
}

void lavaSurface(MaterialRecord m, ivec2 cell, float time, inout Surface s) {
    float slow = time * 0.22;
    uint phase = uint(int(floor(slow)) & 1023);
    float blend = smoothstep(0.0, 1.0, fract(slow));
    ivec3 id = ivec3(cell, 3);
    float now = cellRandom(id, phase * 2u + 40u);
    float next = cellRandom(id, (phase + 1u) * 2u + 40u);
    float heat = mix(mix(now, next, blend), cellRandom(ivec3(cell >> 2, 3), 41u), 0.3);
    vec3 color = heat < 0.4 ? mix(m.base0.rgb, m.base1.rgb, heat / 0.4)
                            : mix(m.base1.rgb, m.accent.rgb, clamp((heat - 0.4) / 0.5, 0.0, 1.0));
    s.albedo = heat > 0.96 ? m.detail.rgb : color;
    s.glow = m.extra.x * mix(0.35, 1.0, smoothstep(0.1, 0.6, heat));
}

struct ReliefHit {
    ivec2 cell;
    vec2 plane;
    float depth;
    float top;
    vec3 normal;
    bool wall;
};

const int RELIEF_STEPS = 10;

ReliefHit marchRelief(FaceFrame f, float amplitude, vec2 dir, vec3 faceNormal) {
    ReliefHit h;
    ivec2 cell = f.cell;
    ivec2 stepDir = ivec2(dir.x > 0.0 ? 1 : -1, dir.y > 0.0 ? 1 : -1);
    vec2 inverse = 1.0 / max(abs(dir), vec2(1e-5));
    vec2 edge = vec2(cell) + vec2(dir.x > 0.0 ? 1.0 : 0.0, dir.y > 0.0 ? 1.0 : 0.0);
    vec2 crossing = abs(edge - f.plane) * inverse;
    float z = 0.0;
    int crossed = -1;
    h.wall = false;
    h.normal = faceNormal;
    for (int i = 0; i < RELIEF_STEPS; ++i) {
        float share = cellTop(f, cell);
        float top = amplitude * share;
        h.cell = cell;
        h.top = share;
        h.depth = max(top, z);
        if (crossed >= 0 && top <= z) {
            h.wall = true;
            h.depth = z;
            vec2 outward = vec2(0.0);
            outward[crossed] = -float(stepDir[crossed]);
            h.normal = f.axis == 0 ? vec3(0.0, outward.y, outward.x)
                                   : (f.axis == 1 ? vec3(outward.x, 0.0, outward.y) : vec3(outward, 0.0));
            break;
        }
        float leave = min(crossing.x, crossing.y);
        if (top < leave)
            break;
        z = leave;
        crossed = crossing.x < crossing.y ? 0 : 1;
        cell[crossed] += stepDir[crossed];
        crossing[crossed] += inverse[crossed];
    }
    h.plane = f.plane + dir * h.depth;
    return h;
}

float reliefOcclusion(FaceFrame f, ivec2 cell, float amplitude, float top, vec2 local) {
    vec4 around = vec4(cellTop(f, cell - ivec2(1, 0)), cellTop(f, cell + ivec2(1, 0)), cellTop(f, cell - ivec2(0, 1)),
                       cellTop(f, cell + ivec2(0, 1)));
    vec4 strength = clamp((top - around) * amplitude * 1.7, 0.0, 1.0);
    vec4 nearness = 1.0 - smoothstep(vec4(0.0), vec4(0.8), vec4(local.x, 1.0 - local.x, local.y, 1.0 - local.y));
    vec4 shade = 1.0 - 0.68 * strength * nearness;
    return shade.x * shade.y * shade.z * shade.w;
}

float reliefSelfShadow(FaceFrame f, ivec2 own, float amplitude, vec2 plane, float depth, vec2 sunDir) {
    float len = length(sunDir);
    if (len < 1e-3 || depth <= 0.001)
        return 1.0;
    float shadow = 0.0;
    for (int k = 0; k < 3; ++k) {
        float s = (0.65 + 0.8 * float(k)) / len;
        if (s >= depth)
            break;
        ivec2 cell = ivec2(floor(plane + sunDir * s));
        if (cell == own)
            continue;
        shadow = max(shadow, clamp((depth - s - amplitude * cellTop(f, cell)) * 3.0 + 0.2, 0.0, 1.0));
    }
    return 1.0 - 0.85 * shadow;
}

bool materialHas(uint tile, uint flag) {
    return (uint(uMaterials.records[tile].extra.y + 0.5) & flag) != 0u;
}

const float SHALLOWEST_VIEW = 0.13;
const float DETAIL_GONE = 1.15;

void addDetail(uint kind, FaceFrame f, vec2 plane, FaceSpan span, inout Surface s) {
    if (kind == DETAIL_NONE || span.wide >= DETAIL_GONE)
        return;
    bool upright = kind == DETAIL_UPRIGHT_WOOD;
    vec2 at = (plane + vec2(f.shift)) / DETAIL_SPAN;
    vec2 gradX = span.dx / DETAIL_SPAN;
    vec2 gradY = span.dy / DETAIL_SPAN;
    vec4 sampled = upright ? textureGrad(tMaterialDetail, vec3(at.yx, float(DETAIL_WOOD)), gradX.yx, gradY.yx)
                           : textureGrad(tMaterialDetail, vec3(at, float(kind)), gradX, gradY);
    float near = 1.0 - smoothstep(0.25, DETAIL_GONE, span.wide);
    vec2 tilt = (sampled.yz * 2.0 - 1.0) * near;
    if (upright)
        tilt = tilt.yx;
    vec3 du = f.axis == 0 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 dv = f.axis == 1 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
    s.normal = normalize(s.normal + du * tilt.x + dv * tilt.y);
    s.albedo *= 1.0 + (sampled.x - 0.5) * 1.5 * near;
    s.occlusion *= 1.0 - 0.55 * near * smoothstep(0.62, 0.42, sampled.w);
    s.roughness = clamp(s.roughness + (0.5 - sampled.x) * 0.30 * near, 0.04, 1.0);
}

Surface evaluateMaterial(uint tile, vec3 position, vec3 normal, vec2 uv, vec3 dx, vec3 dy, vec3 viewDir, vec3 lightDir, float time,
                         vec3 foliageTint) {
    MaterialRecord m = uMaterials.records[tile];
    uint pattern = uint(m.shape.z + 0.5);
#ifndef SOLID_ONLY
    if (pattern == PATTERN_PLANT)
        return plantSurface(m, tile, normal, uv, foliageTint);
#endif

    FaceFrame f = faceFrame(tile, position, normal);
    FaceSpan span = faceSpan(f.axis, dx, dy);
    float reliefAa = max(span.narrow, 0.22 * span.wide);
    float reliefFade = 1.0 - smoothstep(0.30, 1.00, reliefAa);
    float relief = m.extra.w * reliefFade;
    float amplitude = relief * RELIEF_CELLS;

    Surface s;
    s.normal = normal;
    float unseen = m.extra.w * (1.0 - reliefFade);
    s.occlusion = 1.0;
    s.selfShadow = 1.0;
    s.depth = 0.5;
    vec2 plane = f.plane;
    ivec2 cell = f.cell;
    vec2 detailPlane = f.plane;
    float heightTone = 1.0;

    if (amplitude > 0.02) {
        float facing = dot(viewDir, normal);
        ReliefHit h = marchRelief(f, amplitude, -onPlane(f.axis, viewDir) / max(facing, SHALLOWEST_VIEW), normal);
        plane = h.plane;
        cell = h.cell;
        detailPlane = h.wall ? h.plane + h.depth : h.plane;
        s.depth = mix(0.5, h.top, reliefFade);
        heightTone = 1.0 + (0.5 - h.top) * 0.55 * relief;
        if (h.wall) {
            float steepness = smoothstep(0.0, 1.5, amplitude);
            s.normal = normalize(mix(normal, h.normal, steepness));
            s.occlusion = 1.0 - 0.55 * steepness * clamp(h.depth / amplitude, 0.0, 1.0);
            plane = vec2(cell) + 0.5;
        } else {
            vec2 local = clamp(plane - vec2(cell), 0.0, 1.0);
            s.occlusion = reliefOcclusion(f, cell, amplitude, h.top, local);
            float sunFacing = dot(lightDir, normal);
            if (sunFacing > -0.05)
                s.selfShadow = reliefSelfShadow(f, cell, amplitude, plane, h.depth, onPlane(f.axis, lightDir) / max(sunFacing, 0.12));
            vec2 tilt = (vec2(cellRandom(ivec3(cell & 127, 5), 7u), cellRandom(ivec3(cell & 127, 5), 8u)) - 0.5) * (0.34 * relief);
            vec2 e = min(local, 1.0 - local);
            vec2 side = vec2(local.x < 0.5 ? -1.0 : 1.0, local.y < 0.5 ? -1.0 : 1.0);
            tilt += (1.0 - smoothstep(0.0, 0.2, e)) * side * (0.35 * m.extra.z * reliefFade);
            vec3 du = f.axis == 0 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
            vec3 dv = f.axis == 1 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
            s.normal = normalize(normal + du * tilt.x + dv * tilt.y);
        }
    }

    s.occlusion *= 1.0 - 0.55 * unseen;
    s.selfShadow *= 1.0 - 0.50 * unseen;

    vec3 at = materialCoordinate(f, crisp(plane, span.wide));
    vec2 gradX = span.dx / float(MATERIAL_TEXELS);
    vec2 gradY = span.dy / float(MATERIAL_TEXELS);
    vec4 color = textureGrad(tMaterialColor, at, gradX, gradY);
    vec4 finish = textureGrad(tMaterialSurface, at, gradX, gradY);
    s.albedo = color.rgb * heightTone;
    s.albedo *= mix(vec3(1.0), foliageTint, pattern == PATTERN_GRASS_SIDE ? color.a : 1.0);
    s.roughness = finish.r;
    s.metallic = finish.g;
    s.glow = finish.b * GLOW_RANGE;
    s.alpha = 1.0;
    s.flags = uint(m.extra.y + 0.5);
    s.pools = f.axis == 1 ? holdsPuddles(pattern, m.shape.w) : 0.0;
    addDetail((s.flags >> 8u) & 15u, f, detailPlane, span, s);
    if (pattern == PATTERN_LAVA)
        lavaSurface(m, (cell + f.shift) & (MATERIAL_TEXELS - 1), time, s);
#ifndef SOLID_ONLY
    if (pattern == PATTERN_LEAVES)
        s.alpha = wholeLeaves(color.a, span.wide);
    else if (pattern != PATTERN_GRASS_SIDE)
        s.alpha = color.a;
#endif
    return s;
}

#endif
