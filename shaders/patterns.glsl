#ifndef PATTERNS_GLSL
#define PATTERNS_GLSL

#include "material_records.glsl"

const int PATTERN_PERIOD = 128;
const int TORCH_HEAD_ROWS = 3;

struct Pattern {
    vec3 color;
    float roughness;
    float metallic;
    float glow;
    float tinted;
};

struct Cell {
    MaterialRecord m;
    ivec3 id;
    vec2 plane;
    ivec2 pid;
    int axis;
    int layer;
    float cells;
};

Pattern basePattern(MaterialRecord m) {
    Pattern p;
    p.color = m.base0.rgb;
    p.roughness = m.base0.a;
    p.metallic = m.base1.a;
    p.tinted = 1.0;
    p.glow = (uint(m.extra.y + 0.5) & MATERIAL_GLOWS) != 0u ? m.extra.x : 0.0;
    return p;
}

Pattern featureCell(Pattern p, MaterialRecord m, vec3 color) {
    p.color = color;
    p.roughness = m.accent.a;
    p.metallic = m.detail.a;
    p.glow = m.extra.x;
    return p;
}

float latticeNoise(vec2 plane, int waves, uint salt) {
    vec2 p = plane * (float(waves) / float(PATTERN_PERIOD));
    ivec2 low = ivec2(floor(p));
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    ivec2 high = (low + 1) % waves;
    low %= waves;
    float a = mix(cellRandom(ivec3(low, 77), salt), cellRandom(ivec3(high.x, low.y, 77), salt), f.x);
    float b = mix(cellRandom(ivec3(low.x, high.y, 77), salt), cellRandom(ivec3(high, 77), salt), f.x);
    return mix(a, b, f.y);
}

float toneAt(Cell c, uint salt) {
    float broad = latticeNoise(c.plane, 27, salt);
    float mid = latticeNoise(c.plane, 79, salt + 1u);
    float fine = cellRandom(c.id, salt + 2u);
    return clamp(0.5 + (broad - 0.5) * 1.10 + (mid - 0.5) * 0.60 + (fine - 0.5) * 0.20, 0.0, 1.0);
}

bool fleckAt(Cell c) {
    return c.m.shape.w > 0.0 && cellRandom(c.id, 4u) < c.m.shape.w;
}

bool oreAt(Cell c, out float core) {
    ivec3 key = ivec3(c.pid >> 3, c.layer);
    core = 0.0;
    if (cellRandom(key, 24u) >= c.m.shape.w)
        return false;
    vec2 center = 2.6 + 2.8 * vec2(cellRandom(key, 20u), cellRandom(key, 21u));
    float size = 1.5 + 1.4 * cellRandom(key, 22u);
    float reach = length((vec2(c.pid & 7) + 0.5 - center) * vec2(1.0, 1.25)) + 0.9 * (cellRandom(c.id, 23u) - 0.5);
    core = clamp(1.0 - reach / size, 0.0, 1.0);
    return reach < size;
}

int brickLayout(Cell c) {
    return int(c.m.shape.w + 0.001);
}

bool brickMortar(Cell c, out ivec3 key) {
    int style = brickLayout(c);
    int width = style == BRICK_TILES || style == BRICK_SHINGLES ? 4 : 8;
    int row = c.pid.y >> 2;
    int along = (c.pid.x + (row & 1) * (width >> 1)) & (PATTERN_PERIOD - 1);
    int column = along & (width - 1);
    int line = c.pid.y & 3;
    key = ivec3((along - column) / width, row, c.layer);
    return column == 0 || (line == 0 && style != BRICK_SHINGLES);
}

bool plankSeam(Cell c, out ivec3 key, out int along) {
    int row = c.pid.y >> 2;
    along = (c.pid.x + int(cellRandom(ivec3(row, c.layer, 5), 7u) * 31.99)) & (PATTERN_PERIOD - 1);
    key = ivec3(along >> 5, row, c.layer);
    return (c.pid.y & 3) == 0 || (along & 31) == 0;
}

bool creviceAt(Cell c, out ivec3 streak) {
    bool stripped = c.m.shape.w <= 0.0;
    int start = int(cellRandom(ivec3(c.pid.x, c.layer, 9), 9u) * 11.99);
    streak = ivec3(c.pid.x, stripped ? ((c.pid.y + start) & (PATTERN_PERIOD - 1)) >> 4 : int(floor(c.plane.y / 5.0)), c.layer);
    return !stripped && cellRandom(ivec3(c.pid.x, int(floor(c.plane.y / 3.0)), c.layer), 4u) < c.m.shape.w;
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
    int count = int(float(PATTERN_PERIOD) / c.m.shape.w + 0.5);
    float size = float(PATTERN_PERIOD) / float(count);
    vec2 g = c.plane / size;
    ivec2 gi = ivec2(floor(g));
    vec2 gf = fract(g);
    float d1 = 8.0;
    float d2 = 8.0;
    nearest = gi;
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            ivec2 n = (gi + ivec2(i, j) + count) % count;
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
        return p;
    }
    if (avatarHairAt(c, kind, f)) {
        float strand = c.axis == 1 ? r : cellRandom(ivec3(c.pid.x, 0, c.layer), 4u);
        vec3 hair = mix(m.base0.rgb, m.base1.rgb, mix(strand, toneAt(c, 5u), 0.35));
        p.color = jitterLuma(hair, 0.25, r);
        p.roughness = m.base0.a;
        if (kind == AVATAR_HAIR_SIDE)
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
        return p;
    }
    if (kind == AVATAR_SHOE) {
        if (f.y == 0) {
            p.color = jitterLuma(m.accent.rgb, 0.20, r);
            p.roughness = 0.9;
        }
        return p;
    }
    return p;
}

bool frameBeam(Cell c, int variant, out int edge) {
    ivec2 l = c.pid & 15;
    ivec2 d = min(l, 15 - l);
    edge = min(d.x, d.y);
    if (variant == 2)
        return edge < 1 || edge == 4;
    if (variant == 1)
        return edge < 2 || abs(l.x - l.y) < 2 || abs(l.x + l.y - 15) < 2;
    return edge < 2;
}

bool panelGroove(Cell c, out int edge) {
    ivec2 l = c.pid & 15;
    ivec2 d = min(l, 15 - l);
    edge = min(d.x, d.y);
    int variant = int(c.m.shape.w + 0.5);
    return edge == 0 || (variant == PANEL_CUT && edge == 3) || (variant == PANEL_PLATE && edge == 3);
}

bool panelRivet(Cell c) {
    ivec2 l = c.pid & 15;
    ivec2 d = min(l, 15 - l);
    return int(c.m.shape.w + 0.5) == PANEL_PLATE && d.x == 1 && d.y == 1;
}

bool weaveOver(Cell c) {
    return (((c.pid.x >> 1) + c.pid.y) & 1) == 0;
}

bool strawBand(Cell c) {
    int y = c.pid.y & 15;
    return y == 3 || y == 12;
}

int doorPart(Cell c) {
    ivec2 l = c.pid & 15;
    bool upper = c.m.shape.w > 0.5;
    if (upper && l.x >= 4 && l.x <= 11 && l.y >= 4 && l.y <= 13)
        return DOOR_SEAM;
    if (upper || l.x < 2 || l.x > 13 || l.y < 2 || l.y > 13)
        return DOOR_FRAME;
    return (l.x & 3) == 1 ? DOOR_SEAM : DOOR_BOARD;
}

int chestPart(Cell c) {
    ivec2 l = c.pid & 15;
    ivec2 d = min(l, 15 - l);
    bool top = c.axis == 1;
    if (!top && l.x >= 7 && l.x <= 8 && l.y >= 7 && l.y <= 10)
        return CHEST_LOCK;
    if (d.x <= 1 || (top && d.y <= 1))
        return CHEST_IRON;
    return (l.y & 3) == 1 ? CHEST_SEAM : CHEST_BOARD;
}

float depthDefault(Cell c) {
    float clump = 0.55 * cellRandom(c.id >> 1, 6u) + 0.45 * cellRandom(((c.id + 1) >> 2) & 31, 7u);
    return 0.10 + 0.80 * mix(clump, cellRandom(c.id, 8u), 0.30);
}

float turfDepth(Cell c) {
    float tuft = latticeNoise(c.plane, 43, 13u);
    float blade = cellRandom(c.id, 14u);
    float shoot = cellRandom(ivec3(c.pid >> 1, 78), 15u);
    float lean = smoothstep(0.25, 0.75, tuft);
    return clamp(0.04 + 0.34 * lean + 0.42 * blade * (0.4 + 0.6 * blade) + 0.16 * shoot, 0.0, 1.0);
}

const int WORKSHOP_TABLE_TOP = 0;
const int WORKSHOP_TABLE_SIDE = 1;
const int WORKSHOP_FURNACE_COLD = 2;
const int WORKSHOP_FURNACE_LIT = 3;
const int WORKSHOP_BED_HEAD = 4;
const int WORKSHOP_BED_FOOT = 5;
const int WORKSHOP_BED_SIDE = 6;
const int WORKSHOP_FARMLAND = 7;
const int WORKSHOP_RUNES = 8;

int workshopKind(Cell c) {
    return int(c.m.shape.w + 0.5);
}

int furnacePart(ivec2 l) {
    if (l.x >= 3 && l.x <= 12 && l.y >= 2 && l.y <= 7)
        return l.y == 7 && (l.x == 3 || l.x == 12) ? 1 : 2;
    if (l.x >= 2 && l.x <= 13 && l.y >= 1 && l.y <= 8)
        return 1;
    if (l.x >= 4 && l.x <= 11 && (l.y == 11 || l.y == 13))
        return 2;
    return 0;
}

int tablePart(ivec2 l) {
    int edge = min(min(l.x, l.y), min(15 - l.x, 15 - l.y));
    if (edge == 0)
        return 1;
    bool groove = l.x == 5 || l.x == 10 || l.y == 5 || l.y == 10;
    return edge >= 1 && groove ? 2 : 0;
}

int tableSidePart(ivec2 l) {
    if (l.y >= 13)
        return l.y == 13 ? 2 : 1;
    if (l.x <= 1 || l.x >= 14)
        return 1;
    bool handle = (l.x == 5 && l.y >= 3 && l.y <= 8) || (l.y == 5 && l.x >= 9 && l.x <= 10);
    bool steel = (l.y >= 9 && l.y <= 10 && l.x >= 3 && l.x <= 7) || (l.x == 11 && l.y >= 3 && l.y <= 9) || (l.x == 12 && l.y >= 4 && l.y <= 10);
    return steel ? 3 : (handle ? 1 : 0);
}

bool runeAt(Cell c) {
    if (c.m.extra.x > 0.0) {
        ivec2 l = c.pid & 15;
        ivec2 slot = l >> 2;
        ivec2 d = l & 3;
        if (cellRandom(ivec3(c.pid >> 2, 78), 91u) > 0.42)
            return false;
        float turn = cellRandom(ivec3(c.pid >> 2, 78), 92u);
        return turn < 0.33 ? (d.x == 1 && d.y < 3) || (d.y == 1 && d.x < 3) : (turn < 0.66 ? d.x == d.y || d == ivec2(2, 0) : d.y == 2 || (d.x == 0 && slot.x > 0));
    }
    return latticeNoise(c.plane, 21, 91u) * 0.72 + latticeNoise(c.plane, 47, 92u) * 0.28 > 0.54;
}

float workshopDepth(Cell c) {
    ivec2 l = c.pid & 15;
    switch (workshopKind(c)) {
        case WORKSHOP_TABLE_TOP:
            return tablePart(l) == 2 ? 0.85 : 0.12 * cellRandom(c.id, 13u);
        case WORKSHOP_TABLE_SIDE: {
            int part = tableSidePart(l);
            return part == 3 || part == 1 ? 0.0 : 0.55;
        }
        case WORKSHOP_FURNACE_COLD:
        case WORKSHOP_FURNACE_LIT: {
            int part = furnacePart(l);
            return part == 2 ? 1.0 : (part == 1 ? 0.0 : 0.25 + 0.15 * cellRandom(c.id, 13u));
        }
        case WORKSHOP_BED_HEAD: {
            int edge = min(min(l.x, l.y), min(15 - l.x, 15 - l.y));
            return edge >= 2 ? (edge >= 4 ? 0.0 : 0.2) : 0.9;
        }
        case WORKSHOP_FARMLAND:
            return ((l.x >> 1) & 1) == 0 ? 0.25 * cellRandom(c.id, 13u) : 0.70 + 0.30 * cellRandom(c.id, 13u);
        case WORKSHOP_RUNES:
            return c.m.extra.x > 0.0 && runeAt(c) ? 0.8 : 0.2 * cellRandom(c.id, 13u);
        default:
            return 0.35 * cellRandom(c.id, 13u);
    }
}

float cellDepth(Cell c, uint pattern) {
    switch (pattern) {
        case PATTERN_BRICK: {
            ivec3 key;
            bool mortar = brickMortar(c, key);
            if (brickLayout(c) == BRICK_SHINGLES)
                return 0.05 + 0.22 * float(c.pid.y & 3) + 0.10 * cellRandom(key, 3u) + (mortar ? 0.16 : 0.0);
            if (mortar)
                return 1.0;
            return 0.08 + 0.26 * cellRandom(key, 3u);
        }
        case PATTERN_PLANKS: {
            ivec3 key;
            int along;
            if (plankSeam(c, key, along))
                return 0.9;
            return 0.08 + 0.28 * cellRandom(key, 3u);
        }
        case PATTERN_LOG_SIDE: {
            if (c.axis == 1)
                return depthDefault(c);
            ivec3 streak;
            if (creviceAt(c, streak))
                return 0.95;
            return 0.06 + 0.55 * cellRandom(streak, 3u);
        }
        case PATTERN_BIRCH:
            if (c.axis == 1)
                return depthDefault(c);
            return birchMarkAt(c) ? 0.95 : 0.08 + 0.40 * cellRandom(c.id, 3u);
        case PATTERN_LOG_END:
            return c.axis == 1 ? 0.25 + 0.55 * cellRandom(c.id, 3u) : depthDefault(c);
        case PATTERN_WORKSHOP:
            return workshopDepth(c);
        case PATTERN_TURF:
            return turfDepth(c);
        case PATTERN_GRASS_SIDE: {
            int rows;
            if (c.axis == 1)
                return turfDepth(c);
            return stripAt(c, rows) ? 0.45 * cellRandom(c.id, 13u) : 0.55 + 0.45 * cellRandom(c.id, 14u);
        }
        case PATTERN_ORE: {
            float core;
            return oreAt(c, core) ? 0.16 - 0.14 * core : 0.35 + 0.55 * depthDefault(c);
        }
        case PATTERN_PANEL: {
            int edge;
            if (panelGroove(c, edge))
                return edge == 0 ? 1.0 : 0.7;
            return panelRivet(c) ? 0.0 : 0.25;
        }
        case PATTERN_WEAVE:
            if (int(c.m.shape.w + 0.5) == WEAVE_KNIT)
                return weaveOver(c) ? 0.15 : 0.65;
            return strawBand(c) ? 0.0 : 0.25 + 0.60 * cellRandom(ivec3(c.pid.x, c.pid.y >> 3, c.layer), 3u);
        case PATTERN_COBBLE: {
            ivec2 nearest;
            float margin = cobbleMargin(c, nearest);
            float dome = 1.0 - smoothstep(0.35, 2.6, margin);
            return clamp(0.06 + 0.78 * dome + 0.16 * cellRandom(c.id, 26u), 0.0, 1.0);
        }
        case PATTERN_DOOR: {
            int part = doorPart(c);
            return part == DOOR_FRAME ? 0.05 : (part == DOOR_BOARD ? 0.55 : 0.95);
        }
        case PATTERN_CHEST: {
            int part = chestPart(c);
            return part >= CHEST_IRON ? 0.05 : (part == CHEST_BOARD ? 0.45 : 1.0);
        }
        case PATTERN_AVATAR:
            return avatarDepth(c);
        case PATTERN_SPECKLE:
            return depthDefault(c);
        case PATTERN_FRAME: {
            int edge;
            bool beam = frameBeam(c, int(c.m.shape.w + 0.5), edge);
            if (int(c.m.shape.w + 0.5) == 2)
                return beam ? 0.85 : 0.35;
            return beam ? 0.05 + 0.10 * cellRandom(c.id >> 1, 3u) : 0.55;
        }
        case PATTERN_BOOKS: {
            ivec2 l = c.pid & 15;
            bool plank = c.axis == 1 || l.y == 0 || l.y == 7 || l.y == 8 || l.y == 15;
            return plank ? 0.12 + 0.2 * cellRandom(c.id, 3u) : 0.45 + 0.4 * cellRandom(ivec3(l.x >> 1, l.y >> 3, c.layer), 4u);
        }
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
    }
    return p;
}

Pattern patternBrick(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec3 key;
    bool mortar = brickMortar(c, key);
    vec3 brickColor = mix(m.base0.rgb, m.base1.rgb, mix(cellRandom(key, 1u), toneAt(c, 8u), 0.35));
    brickColor = jitterLuma(brickColor, m.shape.y * 0.30, cellRandom(key, 2u));
    brickColor = jitterLuma(brickColor, 0.05, cellRandom(c.id, 3u));
    bool shingles = brickLayout(c) == BRICK_SHINGLES;
    if (shingles)
        brickColor *= 1.06 - 0.09 * float(c.pid.y & 3);
    float patchChance = max(m.shape.w - float(brickLayout(c)), 0.0);
    if (!mortar && cellRandom(ivec3(c.pid >> 1, c.layer), 51u) < patchChance)
        brickColor = mix(brickColor, m.detail.rgb * mix(0.8, 1.15, cellRandom(c.id, 52u)), 0.85);
    if (shingles && mortar)
        brickColor *= 0.62;
    vec3 mortarColor = shingles ? brickColor : jitterLuma(m.accent.rgb, 0.12, cellRandom(c.id, 4u)) * mix(0.9, 1.05, toneAt(c, 9u));
    p.color = mortar ? mortarColor : brickColor;
    p.roughness = mortar ? 0.97 : m.base0.a;
    return p;
}

Pattern patternPlanks(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec3 key;
    int along;
    bool seam = plankSeam(c, key, along);
    vec3 color = mix(m.base0.rgb, m.base1.rgb, 0.12 + 0.76 * cellRandom(key, 1u));
    float grain = 0.65 * cellRandom(ivec3(key.x, c.pid.y, c.layer), 2u) + 0.35 * cellRandom(ivec3(along >> 3, c.pid.y, c.layer), 5u);
    color = jitterLuma(color, m.shape.y * 0.32, grain);
    p.color = seam ? mix(m.accent.rgb, color, 0.22) : jitterLuma(color, 0.03, cellRandom(c.id, 3u));
    p.roughness = seam ? 0.95 : m.base0.a;
    return p;
}

Pattern patternLogSide(Cell c) {
    if (c.axis == 1)
        return patternSpeckle(c);
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec3 streak;
    bool crevice = creviceAt(c, streak);
    float fine = m.shape.w > 0.0 ? 0.30 : 0.08;
    float t = mix(cellRandom(streak, 1u), cellRandom(c.id, 2u), fine);
    vec3 color = jitterLuma(mix(m.base0.rgb, m.base1.rgb, t), m.shape.y * fine, cellRandom(c.id, 3u));
    p.color = crevice ? m.accent.rgb * mix(0.8, 1.2, cellRandom(c.id, 6u)) : color;
    p.roughness = crevice ? 1.0 : m.base0.a;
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
    float tone = mix(0.25 + 0.5 * mod(ring, 2.0), cellRandom(c.id, 1u), 0.20);
    vec3 color = rim ? m.accent.rgb : mix(m.base0.rgb, m.base1.rgb, tone);
    p.color = jitterLuma(color, m.shape.y * 0.3, cellRandom(c.id, 2u));
    p.roughness = rim ? 1.0 : m.base0.a;
    return p;
}

Pattern patternStrip(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    vec3 dirt = jitterLuma(mix(m.base0.rgb, m.base1.rgb, toneAt(c, 1u)), m.shape.y * 0.4, cellRandom(c.id, 3u));
    vec3 grass = mix(m.accent.rgb, m.detail.rgb, mix(cellRandom(c.id, 5u), toneAt(c, 15u), 0.4));
    if (c.axis == 1)
        grass = mix(grass, mix(m.detail.rgb, m.accent.rgb, turfDepth(c)), 0.55);
    grass = jitterLuma(grass, m.shape.y * 0.4, cellRandom(c.id, 6u));
    int depth;
    bool inStrip = stripAt(c, depth);
    p.color = inStrip ? grass : dirt;
    p.roughness = inStrip ? 0.92 : m.base0.a;
    p.tinted = inStrip ? 1.0 : 0.0;
    return p;
}

Pattern patternTurf(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    float shade = 0.55 * (1.0 - turfDepth(c)) + 0.45 * mix(toneAt(c, 1u), cellRandom(c.id, 5u), 0.55);
    p.color = jitterLuma(mix(m.base0.rgb, m.base1.rgb, shade), m.shape.y * 0.85, cellRandom(c.id, 3u));
    p.color *= mix(vec3(0.93, 1.03, 0.88), vec3(1.10, 0.99, 0.94), cellRandom(c.id, 16u));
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
    return p;
}

Pattern patternOre(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    p.color = jitterLuma(mix(m.base0.rgb, m.base1.rgb, toneAt(c, 1u)), m.shape.y * 0.35, cellRandom(c.id, 3u));
    float core;
    if (oreAt(c, core)) {
        vec3 oreColor = mix(m.accent.rgb, m.detail.rgb, clamp(core * 1.5 + 0.35 * cellRandom(c.id, 25u) - 0.1, 0.0, 1.0));
        p = featureCell(p, m, jitterLuma(oreColor, 0.12, cellRandom(c.id, 26u)));
    }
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
    return p;
}

Pattern patternLeaves(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    float t = mix(cellRandom(c.id, 1u), toneAt(c, 2u), 0.55);
    float shade = mix(0.70, 1.10, cellRandom(c.id, 3u));
    p.color = mix(m.base0.rgb, m.base1.rgb, t) * mix(1.0, shade, clamp(m.shape.y, 0.0, 1.0));
    return p;
}

Pattern patternFrame(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    int variant = int(m.shape.w + 0.5);
    int edge;
    bool beam = frameBeam(c, variant, edge);
    vec3 body = jitterLuma(mix(m.base0.rgb, m.base1.rgb, toneAt(c, 1u)), m.shape.y * 0.35, cellRandom(c.id, 3u));
    vec3 wood = mix(m.accent.rgb, m.detail.rgb, mix(cellRandom(ivec3(c.pid.x, 0, c.layer), 5u), cellRandom(c.id, 6u), 0.4));
    p.color = beam ? (variant == 2 ? m.accent.rgb * mix(0.85, 1.1, cellRandom(c.id, 4u)) : wood) : body;
    p.roughness = beam ? 0.88 : m.base0.a;
    return p;
}

Pattern patternBooks(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec2 l = c.pid & 15;
    bool plank = c.axis == 1 || l.y == 0 || l.y == 7 || l.y == 8 || l.y == 15;
    vec3 wood = jitterLuma(mix(m.base0.rgb, m.base1.rgb, toneAt(c, 1u)), 0.25, cellRandom(c.id, 3u));
    int shelf = l.y >= 8 ? 1 : 0;
    int book = l.x >> 1;
    float hue = cellRandom(ivec3(book, shelf, c.layer), 61u);
    float tall = cellRandom(ivec3(book, shelf, c.layer), 62u);
    int baseRow = shelf == 1 ? 9 : 1;
    int height = 4 + int(tall * 2.99);
    vec3 cover = hue < 0.34 ? m.accent.rgb : (hue < 0.68 ? m.detail.rgb : mix(m.accent.rgb, m.detail.rgb, 0.5) * vec3(0.9, 1.1, 0.7));
    cover = jitterLuma(cover, 0.35, cellRandom(ivec3(book, shelf, c.layer), 63u));
    bool gap = (l.x & 1) == 1 && cellRandom(ivec3(book, shelf, c.layer), 64u) < 0.5;
    bool empty = (l.y - baseRow) >= height;
    vec3 inside = m.base0.rgb * 0.32;
    vec3 bookColor = gap ? cover * 0.78 : cover;
    p.color = plank ? wood : (empty ? inside : bookColor);
    p.roughness = plank ? 0.85 : 0.92;
    return p;
}

Pattern patternGlass(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec2 l = c.pid & 15;
    bool rim = l.x == 0 || l.x == 15 || l.y == 0 || l.y == 15;
    p.color = rim ? jitterLuma(m.base0.rgb, 0.2, cellRandom(c.id, 3u)) : m.base1.rgb;
    p.roughness = rim ? 0.3 : 0.05;
    return p;
}

Pattern patternLadder(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec2 l = c.pid & 15;
    bool rail = (l.x >> 1) == 1 || (l.x >> 1) == 6;
    vec3 wood = jitterLuma(mix(m.base0.rgb, m.base1.rgb, cellRandom(ivec3(l.x, 0, c.layer), 1u)), 0.3, cellRandom(c.id, 3u));
    p.color = rail ? wood : m.accent.rgb * mix(0.85, 1.15, cellRandom(c.id, 4u));
    return p;
}

Pattern patternTorch(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec2 l = c.pid & 15;
    int headRow = 8 + int(m.shape.w + 0.5) - TORCH_HEAD_ROWS;
    bool head = (l.y >= headRow && l.y < headRow + TORCH_HEAD_ROWS) || c.axis == 1;
    vec3 wood = jitterLuma(mix(m.base0.rgb, m.base1.rgb, cellRandom(ivec3(c.pid.x, 0, c.layer), 2u)), 0.3, cellRandom(c.id, 3u));
    p.color = wood;
    p.roughness = 0.9;
    p.glow = 0.0;
    if (!head)
        return p;
    float heat = c.axis == 1 ? 1.0 : clamp(float(l.y - headRow) / float(TORCH_HEAD_ROWS), 0.0, 1.0);
    float ember = smoothstep(0.35, 0.95, heat * (0.45 + 0.75 * cellRandom(c.id, 71u)));
    vec3 charred = mix(vec3(0.010, 0.008, 0.007), m.base0.rgb * 0.35, cellRandom(c.id, 72u) * (1.0 - heat));
    p.color = mix(charred, mix(m.accent.rgb, m.detail.rgb, 0.35 * ember), ember);
    p.glow = m.extra.x * ember;
    return p;
}

Pattern patternLantern(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec2 l = c.pid & 15;
    int row = l.y - int(m.shape.w + 0.5);
    bool rib = l.x == 5 || l.x == 10;
    bool frame = c.axis == 1 || row < 2 || row >= 8 || rib;
    float lick = cellRandom(c.id, 71u);
    vec3 iron = jitterLuma(mix(m.base0.rgb, m.base1.rgb, cellRandom(c.id, 2u)), 0.25, cellRandom(c.id, 3u));
    vec3 flame = mix(m.accent.rgb, m.detail.rgb, 0.35 + 0.5 * lick);
    p.color = frame ? iron : flame;
    p.roughness = frame ? 0.5 : 0.35;
    p.metallic = frame ? 0.85 : 0.0;
    p.glow = frame ? 0.0 : m.extra.x;
    return p;
}

vec3 boardColor(Cell c, int board, int along, int across) {
    MaterialRecord m = c.m;
    vec3 color = mix(m.base0.rgb, m.base1.rgb, 0.15 + 0.70 * cellRandom(ivec3(board, c.layer, 3), 9u));
    float grain = 0.65 * cellRandom(ivec3(across, c.layer, 5), 10u) + 0.35 * cellRandom(ivec3(across, along >> 3, c.layer), 11u);
    return jitterLuma(color, m.shape.y * 0.32, grain);
}

Pattern patternChest(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec2 l = c.pid & 15;
    int part = chestPart(c);
    vec3 wood = boardColor(c, l.y >> 2, l.x, l.y) * (part == CHEST_SEAM ? 0.45 : 1.0);
    p.color = part == CHEST_LOCK ? m.detail.rgb : (part == CHEST_IRON ? jitterLuma(m.accent.rgb, 0.10, cellRandom(c.id, 12u)) : wood);
    p.roughness = part >= CHEST_IRON ? 0.5 : m.base0.a;
    p.metallic = part >= CHEST_IRON ? 0.65 : 0.0;
    return p;
}

Pattern patternPanel(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    int edge;
    bool groove = panelGroove(c, edge);
    vec3 body = mix(m.base0.rgb, m.base1.rgb, toneAt(c, 1u));
    p.color = jitterLuma(panelRivet(c) ? m.detail.rgb : (groove ? m.accent.rgb : body), m.shape.y * 0.10, cellRandom(c.id, 3u));
    return p;
}

Pattern patternWeave(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    if (int(m.shape.w + 0.5) == WEAVE_KNIT) {
        float thread = weaveOver(c) ? 1.05 : 0.90;
        p.color = mix(m.base0.rgb, m.base1.rgb, toneAt(c, 1u)) * (thread + 0.04 * float(c.pid.x & 1));
        return p;
    }
    vec3 straw = mix(m.base0.rgb, m.base1.rgb, cellRandom(ivec3(c.pid.x, c.pid.y >> 3, c.layer), 1u));
    p.color = strawBand(c) ? m.accent.rgb : jitterLuma(straw, m.shape.y * 0.3, cellRandom(c.id, 3u));
    return p;
}

Pattern patternWorkshop(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec2 l = c.pid & 15;
    float r = cellRandom(c.id, 3u);
    vec3 body = jitterLuma(mix(m.base0.rgb, m.base1.rgb, mix(toneAt(c, 1u), r, 0.4)), m.shape.y * 0.4, cellRandom(c.id, 4u));
    p.color = body;
    p.glow = 0.0;
    switch (workshopKind(c)) {
        case WORKSHOP_TABLE_TOP: {
            int part = tablePart(l);
            p.color = part == 1 ? jitterLuma(m.accent.rgb, 0.3, r) : (part == 2 ? m.detail.rgb * 0.6 : body);
            break;
        }
        case WORKSHOP_TABLE_SIDE: {
            int part = tableSidePart(l);
            if (part == 3) {
                p.color = jitterLuma(m.detail.rgb, 0.15, r);
                p.roughness = 0.35;
                p.metallic = 0.85;
            } else if (part >= 1) {
                p.color = jitterLuma(m.accent.rgb, 0.3, r) * (part == 2 ? 0.6 : 1.0);
            }
            break;
        }
        case WORKSHOP_FURNACE_COLD:
        case WORKSHOP_FURNACE_LIT: {
            int part = furnacePart(l);
            if (part == 1)
                p.color = jitterLuma(m.accent.rgb, 0.3, r);
            if (part == 2) {
                bool lit = m.extra.x > 0.0 && l.y <= 7;
                float heat = lit ? clamp(1.15 - float(l.y - 2) * 0.17 + (r - 0.5) * 0.7, 0.05, 1.0) : 0.0;
                p.color = lit ? mix(vec3(0.35, 0.03, 0.01), m.detail.rgb, heat) : vec3(0.012);
                p.glow = m.extra.x * heat * heat;
            }
            break;
        }
        case WORKSHOP_BED_HEAD: {
            int edge = min(min(l.x, l.y), min(15 - l.x, 15 - l.y));
            p.color = edge < 2 ? jitterLuma(m.accent.rgb, 0.2, r) : (edge == 2 ? jitterLuma(m.detail.rgb, 0.1, r) : body);
            break;
        }
        case WORKSHOP_BED_FOOT: {
            int edge = min(min(l.x, l.y), min(15 - l.x, 15 - l.y));
            p.color = edge == 2 ? m.detail.rgb : (((l.x + l.y) & 1) == 0 ? body : mix(body, m.accent.rgb, 0.5));
            break;
        }
        case WORKSHOP_BED_SIDE:
            p.color = l.y >= 6 ? jitterLuma(m.accent.rgb, 0.2, r) : (l.y == 5 ? m.detail.rgb : body);
            break;
        case WORKSHOP_FARMLAND:
            p.color = ((l.x >> 1) & 1) == 0 ? mix(body, m.detail.rgb, 0.35 * r) : mix(body, m.accent.rgb, 0.65);
            break;
        default:
            if (runeAt(c)) {
                p.color = m.extra.x > 0.0 ? mix(m.accent.rgb, m.detail.rgb, r) : jitterLuma(mix(m.accent.rgb, m.detail.rgb, r), 0.1, r);
                p.glow = m.extra.x;
            }
            break;
    }
    return p;
}

Pattern patternDoor(Cell c) {
    MaterialRecord m = c.m;
    Pattern p = basePattern(m);
    ivec2 l = c.pid & 15;
    int part = doorPart(c);
    vec3 wood = boardColor(c, part == DOOR_BOARD ? (l.x + 2) >> 2 : 9 + (l.x >> 3), l.y, l.x);
    p.color = part == DOOR_FRAME ? mix(m.accent.rgb, wood, 0.45) : (part == DOOR_SEAM ? m.detail.rgb : wood);
    return p;
}

float shapedAlpha(uint pattern, ivec2 l, float variant) {
    if (pattern == PATTERN_GLASS) {
        bool rim = l.x == 0 || l.x == 15 || l.y == 0 || l.y == 15;
        int sum = l.x + l.y;
        bool glint = l.x >= 2 && l.x <= 13 && l.y >= 2 && l.y <= 13 && (sum == 7 || sum == 8 || sum == 12 || (l.x == 12 && l.y == 12));
        return rim || glint ? 1.0 : 0.0;
    }
    if (pattern == PATTERN_LADDER) {
        bool rail = (l.x >> 1) == 1 || (l.x >> 1) == 6;
        bool rung = (l.y & 3) == 1 || (l.y & 3) == 2;
        return rail || (rung && l.x >= 4 && l.x <= 11) ? 1.0 : 0.0;
    }
    if (pattern == PATTERN_DOOR && variant > 0.5) {
        ivec2 d = min(l, 15 - l);
        int edge = min(d.x, d.y);
        bool window = edge >= 4 && l.y >= 4 && l.y <= 13 && l.x != 7 && l.x != 8 && l.y != 8 && l.y != 9;
        return window ? 0.0 : 1.0;
    }
    return 1.0;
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
        case PATTERN_TURF:
            return patternTurf(c);
        case PATTERN_STRATA:
            return patternStrata(c);
        case PATTERN_ORE:
            return patternOre(c);
        case PATTERN_COBBLE:
            return patternCobble(c);
        case PATTERN_AVATAR:
            return patternAvatar(c);
        case PATTERN_LEAVES:
            return patternLeaves(c);
        case PATTERN_GLASS:
            return patternGlass(c);
        case PATTERN_LADDER:
            return patternLadder(c);
        case PATTERN_TORCH:
            return patternTorch(c);
        case PATTERN_DOOR:
            return patternDoor(c);
        case PATTERN_FRAME:
            return patternFrame(c);
        case PATTERN_BOOKS:
            return patternBooks(c);
        case PATTERN_LANTERN:
            return patternLantern(c);
        case PATTERN_CHEST:
            return patternChest(c);
        case PATTERN_PANEL:
            return patternPanel(c);
        case PATTERN_WEAVE:
            return patternWeave(c);
        case PATTERN_WORKSHOP:
            return patternWorkshop(c);
        default:
            return patternSpeckle(c);
    }
}

#endif
