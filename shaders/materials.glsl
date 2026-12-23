#ifndef MATERIALS_GLSL
#define MATERIALS_GLSL

#include "shared.glsl"

const uint MATERIAL_COUNT = 91u;
const uint SPRITE_COUNT = 15u;
const uint SPRITE_VECTORS = 8u;
const int SPRITE_SIZE = 16;

const uint PATTERN_SPECKLE = 0u;
const uint PATTERN_BRICK = 1u;
const uint PATTERN_PLANKS = 2u;
const uint PATTERN_LOG_SIDE = 3u;
const uint PATTERN_BIRCH = 4u;
const uint PATTERN_LOG_END = 5u;
const uint PATTERN_GRASS_SIDE = 6u;
const uint PATTERN_STRATA = 7u;
const uint PATTERN_ORE = 8u;
const uint PATTERN_COBBLE = 9u;
const uint PATTERN_LEAVES = 10u;
const uint PATTERN_LAVA = 11u;
const uint PATTERN_PLANT = 12u;
const uint PATTERN_AVATAR = 13u;

const uint AVATAR_SKIN = 0u;
const uint AVATAR_FACE = 1u;
const uint AVATAR_HAIR = 2u;
const uint AVATAR_HAIR_SIDE = 3u;
const uint AVATAR_SHIRT = 4u;
const uint AVATAR_PANTS = 5u;
const uint AVATAR_SHOE = 6u;

const int FACE_SKIN = 0;
const int FACE_HAIR = 1;
const int FACE_BROW = 2;
const int FACE_WHITE = 3;
const int FACE_IRIS = 4;
const int FACE_NOSE = 5;
const int FACE_LIP = 6;

const uint MATERIAL_CUTOUT = 1u;
const uint MATERIAL_BIOME_TINT = 2u;
const uint MATERIAL_GLOWS = 4u;

struct MaterialRecord {
    vec4 base0;
    vec4 base1;
    vec4 accent;
    vec4 detail;
    vec4 shape;
    vec4 extra;
};

layout(std140, set = 1, binding = 0) uniform MaterialBlock {
    MaterialRecord records[MATERIAL_COUNT];
    uvec4 sprites[SPRITE_COUNT * SPRITE_VECTORS];
} uMaterials;

uint cellHash(ivec3 cell, uint salt) {
    uvec3 v = uvec3(cell + ivec3(1 << 20));
    uint h = v.x * 0x8da6b343u ^ v.y * 0xd8163841u ^ v.z * 0xcb1ab31fu ^ salt * 0x9e3779b9u;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

float cellRandom(ivec3 cell, uint salt) {
    return float(cellHash(cell, salt) & 0xffffu) * (1.0 / 65535.0);
}

vec3 jitterLuma(vec3 color, float amount, float r) {
    return color * (1.0 + (r - 0.5) * amount);
}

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
};

struct Pattern {
    vec3 color;
    vec3 average;
    float roughness;
    float metallic;
    float glow;
    float alpha;
};

struct Cell {
    MaterialRecord m;
    ivec3 id;
    vec2 plane;
    ivec2 pid;
    int axis;
    int layer;
    float cells;
    float aa;
    float time;
};

const int RELIEF_STEPS = 5;

Cell cellOffset(Cell c, ivec2 d) {
    int size = int(c.cells);
    ivec2 low = c.pid - (c.pid & (size - 1));
    ivec2 target = clamp(c.pid + d, low, low + (size - 1));
    ivec2 shift = target - c.pid;
    Cell n = c;
    n.pid = target;
    n.plane = vec2(target) + 0.5;
    n.id = c.id + (c.axis == 0 ? ivec3(0, shift.y, shift.x) : (c.axis == 1 ? ivec3(shift.x, 0, shift.y) : ivec3(shift.x, shift.y, 0)));
    return n;
}

int planeAxisToWorld(int axis, int planeAxis) {
    if (axis == 0)
        return planeAxis == 0 ? 2 : 1;
    if (axis == 1)
        return planeAxis == 0 ? 0 : 2;
    return planeAxis == 0 ? 0 : 1;
}

vec3 meanColor(MaterialRecord m) {
    return mix(m.base0.rgb, m.base1.rgb, 0.5);
}

Pattern basePattern(MaterialRecord m) {
    Pattern p;
    p.color = m.base0.rgb;
    p.average = meanColor(m);
    p.roughness = m.base0.a;
    p.metallic = m.base1.a;
    p.glow = (uint(m.extra.y + 0.5) & MATERIAL_GLOWS) != 0u ? m.extra.x : 0.0;
    p.alpha = 1.0;
    return p;
}

Pattern featureCell(Pattern p, MaterialRecord m, vec3 color) {
    p.color = color;
    p.roughness = m.accent.a;
    p.metallic = m.detail.a;
    p.glow = m.extra.x;
    return p;
}

float coarseNoise(Cell c, uint salt) {
    return cellRandom(ivec3(floor(vec3(c.id) * 0.25)), salt);
}

float valueNoise3(vec3 p, uint salt) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    ivec3 b = ivec3(i);
    float x00 = mix(cellRandom(b, salt), cellRandom(b + ivec3(1, 0, 0), salt), f.x);
    float x10 = mix(cellRandom(b + ivec3(0, 1, 0), salt), cellRandom(b + ivec3(1, 1, 0), salt), f.x);
    float x01 = mix(cellRandom(b + ivec3(0, 0, 1), salt), cellRandom(b + ivec3(1, 0, 1), salt), f.x);
    float x11 = mix(cellRandom(b + ivec3(0, 1, 1), salt), cellRandom(b + ivec3(1, 1, 1), salt), f.x);
    return mix(mix(x00, x10, f.y), mix(x01, x11, f.y), f.z);
}

float toneAt(Cell c, uint salt) {
    vec3 p = vec3(c.id);
    float broad = valueNoise3(p * 0.21, salt);
    float mid = valueNoise3(p * 0.62 + 11.3, salt + 1u);
    float fine = cellRandom(c.id, salt + 2u);
    return clamp(0.5 + (broad - 0.5) * 1.15 + (mid - 0.5) * 0.55 + (fine - 0.5) * 0.45, 0.0, 1.0);
}

bool fleckAt(Cell c) {
    return c.m.shape.w > 0.0 && cellRandom(c.id, 4u) < c.m.shape.w;
}

bool oreAt(Cell c) {
    ivec3 cluster = ivec3(floor(vec3(c.id) * (1.0 / 3.0)));
    return cellRandom(cluster, 20u) < c.m.shape.w && cellRandom(c.id, 21u) < 0.66;
}

bool brickMortar(Cell c, out ivec3 key) {
    int row = c.pid.y >> 1;
    int along = c.pid.x + (row & 1) * 2;
    key = ivec3(along >> 2, row, c.layer);
    return (c.pid.y & 1) == 0 || (along & 3) == 0;
}

bool plankSeam(Cell c, out ivec3 key, out int along) {
    int row = c.pid.y >> 2;
    int offset = int(cellRandom(ivec3(row, c.layer, 5), 7u) * 15.99);
    along = c.pid.x + offset;
    key = ivec3(along >> 4, row, c.layer);
    return (c.pid.y & 3) == 0 || (along & 15) == 0;
}

bool creviceAt(Cell c, out ivec3 streak) {
    streak = ivec3(c.pid.x, int(floor(c.plane.y / 5.0)), c.layer);
    return cellRandom(ivec3(c.pid.x, int(floor(c.plane.y / 3.0)), c.layer), 4u) < c.m.shape.w;
}

bool birchMarkAt(Cell c) {
    return cellRandom(ivec3(int(floor(c.plane.x * 0.5)), c.pid.y, c.layer), 4u) < c.m.shape.w;
}

bool stripAt(Cell c, out int depth) {
    bool top = c.axis == 1;
    int rows = int(c.cells);
    int fromTop = rows - 1 - (c.id.y & (rows - 1));
    depth = 2 + int(cellRandom(ivec3(c.pid.x, 0, c.layer), 11u) * 2.99) + int(c.m.shape.w * 2.0);
    return top || fromTop < depth || (fromTop == depth && cellRandom(c.id, 12u) < 0.4);
}

float cobbleMargin(Cell c, out ivec2 nearest) {
    float size = c.m.shape.w;
    vec2 g = (vec2(c.pid) + 0.5) / size;
    ivec2 gi = ivec2(floor(g));
    vec2 gf = fract(g);
    float d1 = 8.0;
    float d2 = 8.0;
    nearest = gi;
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            ivec2 n = gi + ivec2(i, j);
            vec2 point = vec2(i, j) + vec2(cellRandom(ivec3(n, c.layer), 31u), cellRandom(ivec3(n, c.layer), 32u)) * 0.8 + 0.1;
            float d = distance(gf, point);
            if (d < d1) {
                d2 = d1;
                d1 = d;
                nearest = n;
            } else if (d < d2) {
                d2 = d;
            }
        }
    }
    return (d2 - d1) * size;
}

int faceFeature(ivec2 f) {
    if (f.y >= 6)
        return FACE_HAIR;
    if (f.y == 5 && (f.x == 0 || f.x == 7))
        return FACE_HAIR;
    if (f.y == 5 && ((f.x >= 1 && f.x <= 2) || (f.x >= 5 && f.x <= 6)))
        return FACE_BROW;
    if (f.y == 3) {
        if (f.x == 1 || f.x == 6)
            return FACE_WHITE;
        if (f.x == 2 || f.x == 5)
            return FACE_IRIS;
    }
    if (f.y == 2 && (f.x == 3 || f.x == 4))
        return FACE_NOSE;
    if (f.y == 1 && f.x >= 2 && f.x <= 5)
        return FACE_LIP;
    return FACE_SKIN;
}

bool avatarHairAt(Cell c, uint kind, ivec2 f) {
    return kind == AVATAR_HAIR || (kind == AVATAR_HAIR_SIDE && f.y >= 4);
}

float avatarDepth(Cell c) {
    uint kind = uint(c.m.shape.w + 0.5);
    ivec2 f = c.pid & 15;
    float r = cellRandom(c.id, 3u);
    if (kind == AVATAR_FACE && c.axis == 2) {
        int feature = faceFeature(f);
        if (feature == FACE_WHITE || feature == FACE_IRIS)
            return 0.78;
        if (feature == FACE_LIP)
            return 0.66;
        if (feature == FACE_BROW)
            return 0.12;
        if (feature == FACE_NOSE)
            return 0.10;
        if (feature == FACE_HAIR)
            return 0.15 + 0.35 * r;
        return 0.42 + 0.14 * r;
    }
    if (avatarHairAt(c, kind, f)) {
        float strand = c.axis == 1 ? r : cellRandom(ivec3(c.pid.x, 0, c.layer), 4u);
        return 0.06 + 0.60 * strand + 0.25 * r;
    }
    if (kind == AVATAR_SHIRT || kind == AVATAR_PANTS)
        return 0.28 + 0.30 * float((f.x + f.y) & 1) + 0.20 * r;
    if (kind == AVATAR_SHOE)
        return (f.y == 0 ? 0.10 : 0.38) + 0.30 * r;
    return 0.36 + 0.32 * r;
}

Pattern patternAvatar(Cell c) {
    MaterialRecord m = c.m;
    uint kind = uint(m.shape.w + 0.5);
    Pattern p = basePattern(m);
    ivec2 f = c.pid & 15;
    float r = cellRandom(c.id, 3u);
    vec3 body = mix(m.base0.rgb, m.base1.rgb, mix(toneAt(c, 1u), cellRandom(c.id, 2u), 0.4));
    body = jitterLuma(body, m.shape.y * 0.30, r);
    p.color = body;
    p.average = meanColor(m);

    if (kind == AVATAR_FACE && c.axis == 2) {
        int feature = faceFeature(f);
        if (feature == FACE_HAIR) {
            p.color = jitterLuma(m.accent.rgb, 0.40, r);
            p.roughness = 0.5;
        } else if (feature == FACE_BROW) {
            p.color = m.accent.rgb * 0.85;
            p.roughness = 0.5;
        } else if (feature == FACE_WHITE) {
            p.color = vec3(0.80, 0.82, 0.84);
            p.roughness = 0.25;
        } else if (feature == FACE_IRIS) {
            p.color = m.detail.rgb * mix(0.85, 1.15, r);
            p.roughness = 0.2;
        } else if (feature == FACE_NOSE) {
            p.color = body * vec3(0.95, 0.86, 0.82);
        } else if (feature == FACE_LIP) {
            p.color = body * (f.x == 3 || f.x == 4 ? vec3(0.78, 0.40, 0.38) : vec3(0.88, 0.55, 0.52));
        }
        p.average = mix(meanColor(m), m.accent.rgb, 0.25);
        return p;
    }
    if (avatarHairAt(c, kind, f)) {
        float strand = c.axis == 1 ? r : cellRandom(ivec3(c.pid.x, 0, c.layer), 4u);
        vec3 hair = mix(m.base0.rgb, m.base1.rgb, mix(strand, toneAt(c, 5u), 0.35));
        p.color = jitterLuma(hair, 0.25, r);
        p.roughness = m.base0.a;
        p.average = meanColor(m);
        if (kind == AVATAR_HAIR_SIDE)
            p.average = mix(meanColor(m), mix(m.accent.rgb, m.detail.rgb, 0.5), 0.5);
        return p;
    }
    if (kind == AVATAR_HAIR_SIDE) {
        p.color = jitterLuma(mix(m.accent.rgb, m.detail.rgb, mix(toneAt(c, 1u), r, 0.4)), 0.14, r);
        p.roughness = 0.6;
        return p;
    }
    if (kind == AVATAR_SHIRT || kind == AVATAR_PANTS) {
        float weave = float((f.x + f.y) & 1);
        p.color = body * mix(0.93, 1.05, weave);
        if (f.y == 0)
            p.color = jitterLuma(m.accent.rgb, 0.20, r);
        p.average = mix(meanColor(m), m.accent.rgb, 0.10);
        return p;
    }
    if (kind == AVATAR_SHOE) {
        if (f.y == 0) {
            p.color = jitterLuma(m.accent.rgb, 0.20, r);
            p.roughness = 0.9;
        }
        p.average = mix(meanColor(m), m.accent.rgb, 0.2);
        return p;
    }
    return p;
}

float depthDefault(Cell c) {
    return 0.10 + 0.80 * mix(cellRandom(c.id, 6u), coarseNoise(c, 7u), 0.35);
}

float cellDepth(Cell c, uint pattern) {
    switch (pattern) {
        case PATTERN_BRICK: {
            ivec3 key;
            if (brickMortar(c, key))
                return 1.0;
            return 0.05 + 0.30 * cellRandom(key, 3u) + 0.12 * cellRandom(c.id, 4u);
        }
        case PATTERN_PLANKS: {
            ivec3 key;
            int along;
            if (plankSeam(c, key, along))
                return 1.0;
            return 0.08 + 0.30 * cellRandom(key, 3u) + 0.14 * cellRandom(ivec3(along >> 3, c.pid.y, c.layer), 4u);
        }
        case PATTERN_LOG_SIDE: {
            if (c.axis == 1)
                return depthDefault(c);
            ivec3 streak;
            if (creviceAt(c, streak))
                return 1.0;
            return 0.06 + 0.55 * cellRandom(streak, 3u);
        }
        case PATTERN_BIRCH:
            if (c.axis == 1)
                return depthDefault(c);
            return birchMarkAt(c) ? 0.95 : 0.08 + 0.40 * cellRandom(c.id, 3u);
        case PATTERN_LOG_END:
            return c.axis == 1 ? 0.25 + 0.55 * cellRandom(c.id, 3u) : depthDefault(c);
        case PATTERN_GRASS_SIDE: {
            int rows;
            if (c.axis == 1)
                return 0.2 + 0.5 * valueNoise3(vec3(c.id) * 0.3, 13u);
            return stripAt(c, rows) ? 0.45 * cellRandom(c.id, 13u) : 0.55 + 0.45 * cellRandom(c.id, 14u);
        }
        case PATTERN_ORE:
            return oreAt(c) ? 0.02 + 0.16 * cellRandom(c.id, 24u) : 0.35 + 0.60 * cellRandom(c.id, 25u);
        case PATTERN_COBBLE: {
            ivec2 nearest;
            float margin = cobbleMargin(c, nearest);
            float dome = 1.0 - smoothstep(0.35, 2.6, margin);
            return clamp(0.06 + 0.78 * dome + 0.16 * cellRandom(c.id, 26u), 0.0, 1.0);
        }
        case PATTERN_AVATAR:
            return avatarDepth(c);
        case PATTERN_SPECKLE:
            return fleckAt(c) ? 1.0 : depthDefault(c);
        default:
            return depthDefault(c);
    }
}

Pattern patternSpeckle(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    p.color = jitterLuma(mix(m.base0.rgb, m.base1.rgb, toneAt(c, 1u)), m.shape.y * 0.35, cellRandom(c.id, 3u));
    float fleck = m.shape.w;
    if (fleck > 0.0) {
        if (fleckAt(c))
            p = featureCell(p, m, mix(m.accent.rgb, m.detail.rgb, cellRandom(c.id, 5u)));
        p.average = mix(p.average, mix(m.accent.rgb, m.detail.rgb, 0.5), fleck);
    }
    return p;
}

Pattern patternBrick(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec3 key;
    bool mortar = brickMortar(c, key);
    vec3 brickColor = mix(m.base0.rgb, m.base1.rgb, mix(cellRandom(key, 1u), toneAt(c, 8u), 0.35));
    brickColor = jitterLuma(brickColor, m.shape.y * 0.35, cellRandom(key, 2u));
    brickColor = jitterLuma(brickColor, 0.10, cellRandom(c.id, 3u));
    vec3 mortarColor = jitterLuma(m.accent.rgb, 0.22, cellRandom(c.id, 4u)) * mix(0.8, 1.05, toneAt(c, 9u));
    p.color = mortar ? mortarColor : brickColor;
    p.roughness = mortar ? 0.97 : m.base0.a;
    p.average = mix(meanColor(m), m.accent.rgb, 0.28);
    return p;
}

Pattern patternPlanks(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec3 key;
    int along;
    bool seam = plankSeam(c, key, along);
    vec3 color = mix(m.base0.rgb, m.base1.rgb, cellRandom(key, 1u));
    float grain = cellRandom(ivec3(along >> 3, c.pid.y, c.layer), 2u);
    color = jitterLuma(color, m.shape.y * 0.35, grain);
    color = jitterLuma(color, 0.07, cellRandom(c.id, 3u));
    p.color = seam ? m.accent.rgb * mix(0.8, 1.15, cellRandom(c.id, 4u)) : color;
    p.roughness = seam ? 0.95 : m.base0.a;
    p.average = mix(meanColor(m), m.accent.rgb, 0.18);
    return p;
}

Pattern patternLogSide(Cell c) {
    if (c.axis == 1)
        return patternSpeckle(c);
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec3 streak;
    bool crevice = creviceAt(c, streak);
    float t = mix(cellRandom(streak, 1u), cellRandom(c.id, 2u), 0.35);
    vec3 color = jitterLuma(mix(m.base0.rgb, m.base1.rgb, t), m.shape.y * 0.3, cellRandom(c.id, 3u));
    p.color = crevice ? m.accent.rgb * mix(0.8, 1.2, cellRandom(c.id, 6u)) : color;
    p.roughness = crevice ? 1.0 : m.base0.a;
    p.average = mix(meanColor(m), m.accent.rgb, m.shape.w * 0.85);
    return p;
}

Pattern patternBirch(Cell c) {
    if (c.axis == 1)
        return patternSpeckle(c);
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    vec3 color = jitterLuma(mix(m.base0.rgb, m.base1.rgb, toneAt(c, 1u)), m.shape.y * 0.4, cellRandom(c.id, 3u));
    bool mark = birchMarkAt(c);
    p.color = mark ? mix(m.accent.rgb, m.detail.rgb, cellRandom(c.id, 5u)) : color;
    p.roughness = mark ? 1.0 : m.base0.a;
    p.average = mix(meanColor(m), mix(m.accent.rgb, m.detail.rgb, 0.5), m.shape.w * 0.9);
    return p;
}

Pattern patternLogEnd(Cell c) {
    if (c.axis != 1)
        return patternSpeckle(c);
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    vec2 q = (fract(c.plane / c.cells) - 0.5) * c.cells;
    float ring = floor(max(abs(q.x), abs(q.y)));
    bool rim = ring >= c.cells * 0.5 - 1.0;
    float tone = mix(mod(ring, 2.0), cellRandom(c.id, 1u), 0.35);
    vec3 color = rim ? m.accent.rgb : mix(m.base0.rgb, m.base1.rgb, tone);
    p.color = jitterLuma(color, m.shape.y * 0.3, cellRandom(c.id, 2u));
    p.roughness = rim ? 1.0 : m.base0.a;
    p.average = mix(meanColor(m), m.accent.rgb, 0.4);
    return p;
}

Pattern patternStrip(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    vec3 dirt = jitterLuma(mix(m.base0.rgb, m.base1.rgb, toneAt(c, 1u)), m.shape.y * 0.4, cellRandom(c.id, 3u));
    vec3 strip = jitterLuma(mix(m.accent.rgb, m.detail.rgb, mix(cellRandom(c.id, 5u), toneAt(c, 15u), 0.4)), m.shape.y * 0.4, cellRandom(c.id, 6u));
    int depth;
    bool inStrip = stripAt(c, depth);
    bool top = c.axis == 1;
    int rows = int(c.cells);
    p.color = inStrip ? strip : dirt;
    p.roughness = inStrip ? 0.92 : m.base0.a;
    float stripShare = top ? 1.0 : (float(depth) + 0.4) / float(rows);
    p.average = mix(meanColor(m), mix(m.accent.rgb, m.detail.rgb, 0.5), stripShare);
    return p;
}

Pattern patternStrata(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    float band = c.axis == 1 ? toneAt(c, 1u) : cellRandom(ivec3(0, int(floor(c.plane.y * 0.25)), 3), 1u);
    float t = mix(band, cellRandom(c.id, 2u), 0.3);
    vec3 color = jitterLuma(mix(m.base0.rgb, m.base1.rgb, t), m.shape.y * 0.4, cellRandom(c.id, 3u));
    float line = c.axis != 1 && cellRandom(ivec3(0, c.pid.y, 4), 3u) < 0.12 ? 1.0 : 0.0;
    p.color = mix(color, m.accent.rgb, line * 0.5);
    p.average = mix(meanColor(m), m.accent.rgb, 0.06);
    return p;
}

Pattern patternOre(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    p.color = jitterLuma(mix(m.base0.rgb, m.base1.rgb, toneAt(c, 1u)), m.shape.y * 0.35, cellRandom(c.id, 3u));
    if (oreAt(c)) {
        vec3 oreColor = mix(m.accent.rgb, m.detail.rgb, cellRandom(c.id, 22u));
        p = featureCell(p, m, jitterLuma(oreColor, 0.25, cellRandom(c.id, 23u)));
    }
    p.average = mix(meanColor(m), mix(m.accent.rgb, m.detail.rgb, 0.5), m.shape.w * 0.66);
    return p;
}

Pattern patternCobble(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec2 nearest;
    float margin = cobbleMargin(c, nearest);
    bool crack = margin < 0.55;
    vec3 stone = mix(m.base0.rgb, m.base1.rgb, mix(cellRandom(ivec3(nearest, c.layer), 33u), toneAt(c, 34u), 0.3));
    stone = jitterLuma(stone, m.shape.y * 0.3, cellRandom(c.id, 3u));
    p.color = crack ? m.accent.rgb * mix(0.85, 1.2, cellRandom(c.id, 36u)) : stone;
    p.roughness = crack ? 1.0 : m.base0.a;
    p.average = mix(meanColor(m), m.accent.rgb, 0.18);
    return p;
}

Pattern patternLeaves(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    float t = mix(cellRandom(c.id, 1u), toneAt(c, 2u), 0.55);
    float shade = mix(0.70, 1.10, cellRandom(c.id, 3u));
    p.color = mix(m.base0.rgb, m.base1.rgb, t) * mix(1.0, shade, clamp(m.shape.y, 0.0, 1.0));
    p.average = meanColor(m) * (0.92 - 0.55 * m.shape.w);
    p.alpha = cellRandom(c.id, 5u) < m.shape.w ? 0.0 : 1.0;
    return p;
}

Pattern patternLava(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    float slow = c.time * 0.22;
    uint phase = uint(int(floor(slow)) & 1023);
    float blend = smoothstep(0.0, 1.0, fract(slow));
    float now = cellRandom(c.id, phase * 2u + 40u);
    float next = cellRandom(c.id, (phase + 1u) * 2u + 40u);
    float heat = mix(mix(now, next, blend), coarseNoise(c, 41u), 0.3);
    vec3 color = heat < 0.4 ? mix(m.base0.rgb, m.base1.rgb, heat / 0.4)
                            : mix(m.base1.rgb, m.accent.rgb, clamp((heat - 0.4) / 0.5, 0.0, 1.0));
    p.color = heat > 0.96 ? m.detail.rgb : color;
    p.glow = m.extra.x * mix(0.35, 1.0, smoothstep(0.1, 0.6, heat));
    p.average = mix(m.base1.rgb, m.accent.rgb, 0.3);
    return p;
}

Pattern evaluatePattern(Cell c, uint pattern) {
    switch (pattern) {
        case PATTERN_BRICK:
            return patternBrick(c);
        case PATTERN_PLANKS:
            return patternPlanks(c);
        case PATTERN_LOG_SIDE:
            return patternLogSide(c);
        case PATTERN_BIRCH:
            return patternBirch(c);
        case PATTERN_LOG_END:
            return patternLogEnd(c);
        case PATTERN_GRASS_SIDE:
            return patternStrip(c);
        case PATTERN_STRATA:
            return patternStrata(c);
        case PATTERN_ORE:
            return patternOre(c);
        case PATTERN_COBBLE:
            return patternCobble(c);
        case PATTERN_LEAVES:
            return patternLeaves(c);
        case PATTERN_LAVA:
            return patternLava(c);
        case PATTERN_AVATAR:
            return patternAvatar(c);
        default:
            return patternSpeckle(c);
    }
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

float leafDetail(float aa) {
    return 1.0 - smoothstep(0.35, 0.70, aa);
}

float leafCoverage(MaterialRecord m, vec3 world, vec3 normal, float footprint) {
    float cells = m.shape.x;
    ivec3 id = ivec3(floor(world * cells - normal * 0.25));
    float hole = cellRandom(id, 5u) < m.shape.w ? 1.0 : 0.0;
    return mix(1.0, 1.0 - hole, leafDetail(footprint * cells));
}

float materialCoverage(uint tile, vec3 world, vec3 normal, vec2 uv, float footprint) {
    MaterialRecord m = uMaterials.records[tile];
    uint pattern = uint(m.shape.z + 0.5);
    if (pattern == PATTERN_PLANT) {
        uint value;
        ivec2 pixel;
        return plantCoverage(m, tile, uv, value, pixel);
    }
    if (pattern == PATTERN_LEAVES)
        return leafCoverage(m, world, normal, footprint);
    return 1.0;
}

Surface plantSurface(MaterialRecord m, uint tile, vec3 normal, vec2 uv) {
    uint value;
    ivec2 pixel;
    float alpha = plantCoverage(m, tile, uv, value, pixel);
    vec3 color = value == 1u ? m.base0.rgb : (value == 2u ? m.base1.rgb : (value == 3u ? m.accent.rgb : m.detail.rgb));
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
    return s;
}

struct ReliefHit {
    Cell cell;
    vec2 plane;
    float depth;
    float top;
    vec3 normal;
    bool wall;
};

ReliefHit marchRelief(Cell base, uint pattern, float amplitude, vec2 q0, vec2 dir, vec3 faceNormal) {
    ReliefHit h;
    ivec2 cp = ivec2(floor(q0));
    ivec2 stepDir = ivec2(dir.x > 0.0 ? 1 : -1, dir.y > 0.0 ? 1 : -1);
    vec2 inv = 1.0 / max(abs(dir), vec2(1e-5));
    vec2 nextEdge = vec2(cp) + vec2(dir.x > 0.0 ? 1.0 : 0.0, dir.y > 0.0 ? 1.0 : 0.0);
    vec2 tNext = abs(nextEdge - q0) * inv;
    float z = 0.0;
    int lastAxis = -1;
    h.wall = false;
    h.normal = faceNormal;
    h.cell = base;
    h.top = 0.0;
    h.depth = 0.0;
    for (int i = 0; i < RELIEF_STEPS; ++i) {
        Cell cc = cellOffset(base, cp - base.pid);
        float frac = cellDepth(cc, pattern);
        float top = amplitude * frac;
        float zExit = min(tNext.x, tNext.y);
        h.cell = cc;
        h.top = frac;
        if (lastAxis >= 0 && top <= z) {
            h.wall = true;
            h.depth = z;
            int worldAxis = planeAxisToWorld(base.axis, lastAxis);
            h.normal = vec3(0.0);
            h.normal[worldAxis] = -float(stepDir[lastAxis]);
            break;
        }
        if (top < zExit || i == RELIEF_STEPS - 1) {
            h.depth = max(top, z);
            break;
        }
        z = zExit;
        if (tNext.x < tNext.y) {
            cp.x += stepDir.x;
            tNext.x += inv.x;
            lastAxis = 0;
        } else {
            cp.y += stepDir.y;
            tNext.y += inv.y;
            lastAxis = 1;
        }
    }
    h.plane = q0 + dir * h.depth;
    return h;
}

float reliefOcclusion(Cell hitCell, uint pattern, float amplitude, float top, vec2 local) {
    vec2 edge = min(local, 1.0 - local);
    float occlusion = 1.0;
    for (int k = 0; k < 4; ++k) {
        ivec2 d = k == 0 ? ivec2(-1, 0) : (k == 1 ? ivec2(1, 0) : (k == 2 ? ivec2(0, -1) : ivec2(0, 1)));
        float distance = k < 2 ? (k == 0 ? local.x : 1.0 - local.x) : (k == 2 ? local.y : 1.0 - local.y);
        float rise = (top - cellDepth(cellOffset(hitCell, d), pattern)) * amplitude;
        float strength = clamp(rise * 1.7, 0.0, 1.0);
        float nearness = 1.0 - smoothstep(0.0, 0.8, distance);
        occlusion *= 1.0 - 0.68 * strength * nearness;
    }
    return occlusion;
}

float reliefSelfShadow(Cell hitCell, uint pattern, float amplitude, vec2 q, float z, vec2 sunDir) {
    float len = length(sunDir);
    if (len < 1e-3 || z <= 0.001)
        return 1.0;
    ivec2 own = hitCell.pid;
    float shadow = 0.0;
    for (int k = 0; k < 3; ++k) {
        float distance = 0.65 + 0.8 * float(k);
        float s = distance / len;
        if (s >= z)
            break;
        vec2 pk = q + sunDir * s;
        ivec2 pc = ivec2(floor(pk));
        if (pc == own)
            continue;
        float top = amplitude * cellDepth(cellOffset(hitCell, pc - own), pattern);
        float rayDepth = z - s;
        shadow = max(shadow, clamp((rayDepth - top) * 3.0 + 0.2, 0.0, 1.0));
    }
    return 1.0 - 0.85 * shadow;
}

Pattern filteredPattern(Cell hit, uint pattern, vec2 plane, float aa, out float detail) {
    float spread = smoothstep(0.12, 0.30, aa) * (1.0 - smoothstep(1.4, 2.2, aa));
    float density = (1.0 + spread) / max(aa * aa, 0.0001);
    detail = clamp(density, 0.0, 1.0);
    detail *= sqrt(detail);

    vec2 reach = vec2(0.25, 0.18) * (aa * spread);
    ivec2 first = spread > 0.0 ? ivec2(floor(plane - reach)) : hit.pid;
    ivec2 second = ivec2(floor(plane + reach));
    float secondShare = (spread > 0.0 && second != first) ? 0.5 * spread : 0.0;

    Pattern sum;
    sum.color = vec3(0.0);
    sum.average = vec3(0.0);
    sum.roughness = 0.0;
    sum.metallic = 0.0;
    sum.glow = 0.0;
    sum.alpha = 1.0;
    [[dont_unroll]] for (int i = 0; i < 2; ++i) {
        float share = i == 0 ? 1.0 - secondShare : secondShare;
        if (share <= 0.0)
            continue;
        Pattern q = evaluatePattern(cellOffset(hit, (i == 0 ? first : second) - hit.pid), pattern);
        sum.color += q.color * share;
        sum.average += q.average * share;
        sum.roughness += q.roughness * share;
        sum.metallic += q.metallic * share;
        sum.glow += q.glow * share;
    }
    return sum;
}

Surface evaluateMaterial(uint tile, vec3 world, vec3 normal, vec2 uv, float footprint, vec3 viewDir, vec3 lightDir, float time) {
    MaterialRecord m = uMaterials.records[tile];
    uint pattern = uint(m.shape.z + 0.5);
    if (pattern == PATTERN_PLANT)
        return plantSurface(m, tile, normal, uv);

    float cells = m.shape.x;
    vec3 an = abs(normal);
    int axis = an.x > 0.5 ? 0 : (an.y > 0.5 ? 1 : 2);
    vec3 scaled = world * cells;

    Cell c;
    c.m = m;
    c.cells = cells;
    c.axis = axis;
    c.time = time;
    c.id = ivec3(floor(scaled - normal * 0.25));
    vec2 planeRaw = axis == 0 ? scaled.zy : (axis == 1 ? scaled.xz : scaled.xy);
    c.pid = ivec2(floor(planeRaw));
    c.plane = vec2(c.pid) + 0.5;
    c.layer = c.id[axis] + axis * 100003;
    c.aa = footprint * cells;
    float detail = 1.0;
    float referenceAa = footprint * 8.0;
    float bevelDetail = 1.0 - smoothstep(0.07, 0.28, referenceAa);
    float reliefFade = 1.0 - smoothstep(0.10, 0.34, referenceAa);
    float grazing = smoothstep(0.08, 0.40, dot(viewDir, normal));
    float amplitude = m.extra.w * 0.2 * cells * reliefFade * mix(0.35, 1.0, grazing);

    Cell hitCell = c;
    vec2 hitPlane = planeRaw;
    vec3 shaded = normal;
    float hitDepth = 0.0;
    float topFraction = 0.5;
    bool wall = false;
    float occlusion = 1.0;
    float selfShadow = 1.0;

    if (amplitude > 0.02) {
        vec2 viewPlane = axis == 0 ? viewDir.zy : (axis == 1 ? viewDir.xz : viewDir.xy);
        float viewNormal = max(dot(viewDir, normal), 0.28);
        ReliefHit h = marchRelief(c, pattern, amplitude, planeRaw, -viewPlane / viewNormal, normal);
        hitCell = h.cell;
        hitPlane = h.plane;
        shaded = h.normal;
        hitDepth = h.depth;
        topFraction = h.top;
        wall = h.wall;
        vec2 local = clamp(hitPlane - vec2(hitCell.pid), 0.0, 1.0);
        if (wall) {
            occlusion = 1.0 - 0.55 * clamp(hitDepth / amplitude, 0.0, 1.0);
        } else {
            occlusion = reliefOcclusion(hitCell, pattern, amplitude, topFraction, local);
            vec2 lightPlane = axis == 0 ? lightDir.zy : (axis == 1 ? lightDir.xz : lightDir.xy);
            float lightNormal = max(dot(lightDir, normal), 0.12);
            selfShadow = reliefSelfShadow(hitCell, pattern, amplitude, hitPlane, hitDepth, lightPlane / lightNormal);
            vec3 du = axis == 0 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
            vec3 dv = axis == 1 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
            vec2 tilt = (vec2(cellRandom(hitCell.id, 7u), cellRandom(hitCell.id, 8u)) - 0.5) * 0.60 * reliefFade;
            vec2 e = min(local, 1.0 - local);
            vec2 side = vec2(local.x < 0.5 ? -1.0 : 1.0, local.y < 0.5 ? -1.0 : 1.0);
            vec2 slope = (1.0 - smoothstep(0.0, 0.2, e)) * side * (0.35 * m.extra.z * reliefFade);
            shaded = normalize(normal + du * (tilt.x + slope.x) + dv * (tilt.y + slope.y));
        }
    } else if (m.extra.z > 0.0 && bevelDetail > 0.0) {
        vec2 f = fract(planeRaw);
        vec2 e = min(f, 1.0 - f);
        vec2 side = vec2(f.x < 0.5 ? -1.0 : 1.0, f.y < 0.5 ? -1.0 : 1.0);
        vec2 slope = (1.0 - smoothstep(0.0, 0.16, e)) * side;
        vec3 du = axis == 0 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
        vec3 dv = axis == 1 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
        shaded = normalize(normal + (du * slope.x + dv * slope.y) * (0.7 * m.extra.z * bevelDetail));
        float groove = 1.0 - smoothstep(0.0, 0.25, min(e.x, e.y));
        occlusion = 1.0 - 0.30 * m.extra.z * bevelDetail * groove;
    }

    Pattern p = filteredPattern(hitCell, pattern, hitPlane, c.aa, detail);

    float heightTone = mix(0.94, mix(0.72, 1.08, 1.0 - topFraction), reliefFade);
    Surface s;
    s.albedo = mix(p.average, p.color, detail) * (amplitude > 0.02 ? heightTone : 1.0);
    s.roughness = p.roughness;
    s.metallic = p.metallic;
    s.glow = p.glow;
    s.occlusion = occlusion;
    s.alpha = pattern == PATTERN_LEAVES ? mix(1.0, cellRandom(c.id, 5u) < m.shape.w ? 0.0 : 1.0, leafDetail(c.aa)) : 1.0;
    s.normal = shaded;
    s.flags = uint(m.extra.y + 0.5);
    s.selfShadow = selfShadow;
    return s;
}

#endif
