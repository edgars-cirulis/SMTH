#ifndef MATERIAL_RECORDS_GLSL
#define MATERIAL_RECORDS_GLSL

#include "plant_tile.glsl"

const uint MATERIAL_COUNT = 243u;
const uint SPRITE_COUNT = 19u;
const uint SPRITE_VECTORS = 8u;
const int SPRITE_SIZE = 16;

const uint MATERIAL_FACES = 2u;
const uint FACE_SIDE = 0u;
const uint FACE_TOP = 1u;
const float GLOW_RANGE = 4.0;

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
const uint PATTERN_GLASS = 14u;
const uint PATTERN_LADDER = 15u;
const uint PATTERN_TORCH = 16u;
const uint PATTERN_DOOR = 17u;
const uint PATTERN_FRAME = 18u;
const uint PATTERN_BOOKS = 19u;
const uint PATTERN_LANTERN = 20u;
const uint PATTERN_CHEST = 21u;
const uint PATTERN_PANEL = 22u;
const uint PATTERN_WEAVE = 23u;
const uint PATTERN_TURF = 24u;
const uint PATTERN_WORKSHOP = 25u;

const int PANEL_PLATE = 1;
const int PANEL_CUT = 2;
const int WEAVE_KNIT = 0;
const int BRICK_TILES = 1;
const int BRICK_SHINGLES = 3;

const int DOOR_BOARD = 0;
const int DOOR_SEAM = 1;
const int DOOR_FRAME = 2;
const int CHEST_BOARD = 0;
const int CHEST_SEAM = 1;
const int CHEST_IRON = 2;
const int CHEST_LOCK = 3;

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
const uint MATERIAL_PATCHY = 8u;

struct MaterialRecord {
    vec4 base0;
    vec4 base1;
    vec4 accent;
    vec4 detail;
    vec4 shape;
    vec4 extra;
};

layout(std430, set = 1, binding = 0) readonly buffer MaterialBlock {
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

#endif
