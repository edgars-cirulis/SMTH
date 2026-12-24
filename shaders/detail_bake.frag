#version 450
#extension GL_GOOGLE_include_directive : require

#include "detail_kinds.glsl"

layout(location = 0) out vec4 outDetail;

layout(push_constant) uniform BakePush {
    uint columns;
} pc;

uint mixBits(uvec3 v) {
    uint h = v.x * 0x8da6b343u ^ v.y * 0xd8163841u ^ v.z * 0xcb1ab31fu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    return h ^ (h >> 16);
}

float chance(ivec2 cell, ivec2 waves, uint salt) {
    ivec2 wrapped = ((cell % waves) + waves) % waves;
    return float(mixBits(uvec3(wrapped, salt)) & 0xffffffu) / 16777215.0;
}

float noise(vec2 at, ivec2 waves, uint salt) {
    vec2 p = at * vec2(waves);
    ivec2 low = ivec2(floor(p));
    vec2 f = fract(p);
    f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float a = mix(chance(low, waves, salt), chance(low + ivec2(1, 0), waves, salt), f.x);
    float b = mix(chance(low + ivec2(0, 1), waves, salt), chance(low + ivec2(1), waves, salt), f.x);
    return mix(a, b, f.y);
}

float layered(vec2 at, ivec2 waves, int octaves, uint salt) {
    float sum = 0.0;
    float weight = 0.5;
    float total = 0.0;
    for (int i = 0; i < octaves; ++i) {
        sum += weight * noise(at, waves, salt + uint(i) * 17u);
        total += weight;
        waves *= 2;
        weight *= 0.5;
    }
    return sum / total;
}

float crease(float value, float width) {
    return 1.0 - smoothstep(0.0, width, abs(value - 0.5));
}

vec3 lumps(vec2 at, int waves, uint salt) {
    vec2 p = at * float(waves);
    ivec2 cell = ivec2(floor(p));
    vec2 inside = fract(p);
    float nearest = 8.0;
    float second = 8.0;
    float id = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            ivec2 other = cell + ivec2(x, y);
            vec2 point = vec2(x, y) + 0.15 + 0.7 * vec2(chance(other, ivec2(waves), salt), chance(other, ivec2(waves), salt + 1u));
            float d = distance(inside, point);
            if (d < nearest) {
                second = nearest;
                nearest = d;
                id = chance(other, ivec2(waves), salt + 2u);
            } else {
                second = min(second, d);
            }
        }
    }
    return vec3(nearest, second - nearest, id);
}

vec2 rock(vec2 at) {
    vec2 bent = at + 0.05 * (vec2(layered(at, ivec2(6), 3, 3u), layered(at, ivec2(6), 3, 4u)) - 0.5);
    float body = layered(bent, ivec2(7, 9), 5, 10u);
    float steps = body * 9.0;
    float flake = (floor(steps) + smoothstep(0.55, 1.0, fract(steps))) / 9.0;
    float edge = smoothstep(0.55, 0.80, fract(steps)) * smoothstep(1.0, 0.85, fract(steps));
    float crack = crease(layered(bent, ivec2(3, 4), 4, 30u), 0.007) * smoothstep(0.42, 0.58, noise(at, ivec2(7), 31u));
    float grain = noise(at, ivec2(120), 40u);
    float pits = smoothstep(0.70, 0.88, noise(at, ivec2(84), 50u));
    float mineral = smoothstep(0.82, 0.96, noise(at, ivec2(170), 60u));
    float height = 0.95 * flake + 0.12 * grain - 0.40 * crack - 0.16 * pits;
    return vec2(height, 0.5 + 0.62 * (flake - 0.5) - 0.10 * edge + 0.10 * (grain - 0.5) - 0.30 * crack - 0.14 * pits + 0.15 * mineral);
}

vec2 soil(vec2 at) {
    vec2 bent = at + 0.02 * (vec2(noise(at, ivec2(14), 3u), noise(at, ivec2(14), 4u)) - 0.5);
    vec3 clods = lumps(bent, 26, 70u);
    vec3 crumbs = lumps(bent, 74, 80u);
    vec3 pebbles = lumps(at, 15, 90u);
    float stone = pebbles.z > 0.80 ? smoothstep(0.30, 0.20, pebbles.x) : 0.0;
    float root = crease(noise(bent, ivec2(7, 5), 95u), 0.012) * smoothstep(0.45, 0.6, noise(at, ivec2(6), 96u));
    float height = 0.34 * (1.0 - clods.x) + 0.22 * (1.0 - crumbs.x) + 0.12 * noise(at, ivec2(170), 97u) + 0.42 * stone + 0.18 * root;
    float tone = 0.46 + 0.26 * (clods.z - 0.5) + 0.20 * (crumbs.z - 0.5) - 0.16 * smoothstep(0.12, 0.0, clods.y) + 0.22 * stone * (0.4 + pebbles.z) + 0.10 * root;
    return vec2(height, tone);
}

vec2 sand(vec2 at) {
    float wave = at.y * 9.0 + 1.6 * (layered(at, ivec2(3), 3, 110u) - 0.5);
    float ripple = 0.5 + 0.5 * sin(6.2831853 * wave);
    float grains = noise(at, ivec2(230), 111u);
    float coarse = lumps(at, 120, 112u).z;
    float bright = smoothstep(0.93, 0.98, coarse);
    float dark = smoothstep(0.06, 0.02, coarse);
    return vec2(0.12 * ripple + 0.20 * grains + 0.08 * coarse, 0.49 + 0.05 * (ripple - 0.5) + 0.20 * (grains - 0.5) + 0.20 * bright - 0.22 * dark);
}

vec2 wood(vec2 at) {
    vec2 boards = at * vec2(4.0, 8.0);
    ivec2 board = ivec2(floor(boards));
    vec2 inside = fract(boards) - vec2(0.3 + 0.4 * chance(board, ivec2(4, 8), 126u), 0.5);
    vec2 toKnot = inside * vec2(8.0, 4.0);
    float knotDistance = chance(board, ivec2(4, 8), 125u) < 0.17 ? length(toKnot * vec2(0.8, 1.15)) : 9.0;
    float pull = exp(-knotDistance * knotDistance * 0.45);
    float drift = layered(at, ivec2(3, 9), 3, 130u) - 0.5;
    vec2 bent = vec2(at.x, at.y + 0.030 * drift + 0.020 * pull * sign(toKnot.y));
    float fibre = 0.55 * noise(bent, ivec2(4, 110), 131u) + 0.45 * noise(bent, ivec2(9, 230), 132u);
    float ring = 0.5 + 0.5 * sin(6.2831853 * (bent.y * 24.0 + 2.6 * drift));
    ring = smoothstep(0.25, 1.0, ring);
    ivec2 slots = ivec2(26, 170);
    vec2 pores = bent * vec2(slots);
    ivec2 slot = ivec2(floor(pores));
    pores.x += chance(ivec2(0, slot.y), slots, 134u);
    slot = ivec2(floor(pores));
    vec2 where = fract(pores);
    float pore = chance(slot, slots, 133u) < 0.13 ? smoothstep(0.0, 0.3, where.x) * smoothstep(1.0, 0.5, where.x) * smoothstep(0.5, 0.0, abs(where.y - 0.5)) : 0.0;
    float knot = smoothstep(0.75, 0.55, knotDistance);
    float rim = smoothstep(0.55, 0.75, knotDistance) * smoothstep(1.1, 0.8, knotDistance);
    float swirl = 0.5 + 0.5 * sin(knotDistance * 26.0);
    float height = 0.24 * fibre + 0.08 * (1.0 - ring) - 0.12 * pore - 0.10 * rim + 0.06 * knot * swirl;
    float tone = 0.54 + 0.36 * (fibre - 0.5) - 0.17 * ring - 0.18 * pore + 0.12 * drift;
    return vec2(height, tone - 0.20 * knot * (0.7 + 0.3 * swirl) - 0.14 * rim);
}

vec2 bark(vec2 at) {
    vec2 bent = at + vec2(0.030 * (layered(at, ivec2(6, 4), 3, 150u) - 0.5), 0.0);
    float ridges = abs(2.0 * noise(bent, ivec2(18, 5), 151u) - 1.0);
    float plates = lumps(vec2(bent.x, bent.y), 16, 152u).y;
    float fine = noise(bent, ivec2(110, 22), 153u);
    float gap = smoothstep(0.16, 0.0, ridges);
    float height = 0.55 * smoothstep(0.0, 0.55, ridges) + 0.16 * smoothstep(0.0, 0.18, plates) + 0.16 * fine;
    return vec2(height, 0.52 + 0.24 * (fine - 0.5) - 0.32 * gap - 0.10 * smoothstep(0.08, 0.0, plates) + 0.14 * (ridges - 0.4));
}

vec2 clay(vec2 at) {
    float body = layered(at, ivec2(8), 5, 170u);
    float pits = smoothstep(0.16, 0.06, lumps(at, 44, 171u).x) * step(0.55, chance(ivec2(floor(at * 44.0)), ivec2(44), 172u));
    float hair = crease(layered(at, ivec2(5), 4, 173u), 0.006) * smoothstep(0.50, 0.62, noise(at, ivec2(5), 174u));
    float grit = noise(at, ivec2(200), 175u);
    return vec2(0.24 * body - 0.22 * pits - 0.24 * hair + 0.08 * grit, 0.5 + 0.30 * (body - 0.5) - 0.18 * pits - 0.22 * hair + 0.10 * (grit - 0.5));
}

vec2 metal(vec2 at) {
    float brushed = 0.55 * noise(at, ivec2(4, 230), 190u) + 0.45 * noise(at, ivec2(9, 256), 191u);
    float dents = layered(at, ivec2(5), 3, 192u);
    vec2 slanted = vec2(at.x + at.y, at.y - at.x);
    float scratch = crease(noise(slanted, ivec2(3, 22), 193u), 0.004) * smoothstep(0.55, 0.65, noise(at, ivec2(7), 194u));
    float stain = smoothstep(0.55, 0.85, layered(at, ivec2(6), 4, 195u));
    return vec2(0.06 * brushed + 0.16 * dents - 0.12 * scratch, 0.5 + 0.12 * (brushed - 0.5) + 0.18 * scratch - 0.16 * stain);
}

vec2 cloth(vec2 at) {
    vec2 threads = at * 64.0 + 0.10 * (vec2(noise(at, ivec2(20), 210u), noise(at, ivec2(20), 211u)) - 0.5);
    ivec2 cell = ivec2(floor(threads));
    vec2 inside = fract(threads) - 0.5;
    bool over = ((cell.x + cell.y) & 1) == 0;
    float round_ = sqrt(max(1.0 - 4.0 * (over ? inside.y * inside.y : inside.x * inside.x), 0.0));
    float arch = 1.0 - 1.4 * (over ? inside.x * inside.x : inside.y * inside.y);
    float fuzz = noise(at, ivec2(240), 212u);
    float yarn = chance(over ? ivec2(cell.y, 0) : ivec2(cell.x, 1), ivec2(64), 213u);
    float height = 0.30 * round_ * arch + 0.10 * fuzz;
    return vec2(height, 0.42 + 0.20 * round_ * arch + 0.12 * (yarn - 0.5) + 0.10 * (fuzz - 0.5) + 0.12 * (layered(at, ivec2(5), 3, 214u) - 0.5));
}

vec2 grass(vec2 at) {
    float height = 0.0;
    float tone = 0.28;
    for (uint layer = 0u; layer < 5u; ++layer) {
        ivec2 waves = ivec2(28 + 4 * int(layer));
        vec2 p = at * vec2(waves);
        ivec2 cell = ivec2(floor(p));
        for (int y = -2; y <= 2; ++y) {
            for (int x = -2; x <= 2; ++x) {
                ivec2 other = cell + ivec2(x, y);
                vec2 root = vec2(other) + vec2(chance(other, waves, 230u + layer), chance(other, waves, 240u + layer));
                float angle = 6.2831853 * chance(other, waves, 250u + layer);
                float reach = 1.2 + 0.8 * chance(other, waves, 260u + layer);
                vec2 along = vec2(cos(angle), sin(angle));
                vec2 away = p - root;
                float share = dot(away, along) / reach;
                if (share < 0.0 || share > 1.0)
                    continue;
                float bow = 0.5 * (chance(other, waves, 270u + layer) - 0.5) * share * share;
                float aside = dot(away, vec2(-along.y, along.x)) - bow;
                float width = 0.17 * sqrt(1.0 - share);
                float blade = smoothstep(width, 0.4 * width, abs(aside));
                float raised = 0.10 + 0.12 * float(layer) + 0.26 * share;
                if (blade * raised > height) {
                    height = blade * raised;
                    tone = 0.36 + 0.26 * share + 0.22 * (chance(other, waves, 280u + layer) - 0.5) + 0.035 * float(layer) - 0.06 * (1.0 - blade);
                }
            }
        }
    }
    return vec2(height, tone);
}

vec2 snow(vec2 at) {
    float soft = layered(at, ivec2(6), 4, 280u);
    float crystals = noise(at, ivec2(210), 281u);
    float sparkle = smoothstep(0.965, 0.99, chance(ivec2(floor(at * 256.0)), ivec2(256), 282u));
    return vec2(0.30 * soft + 0.10 * crystals, 0.49 + 0.10 * (soft - 0.5) + 0.07 * (crystals - 0.5) + 0.22 * sparkle);
}

vec2 hide(vec2 at) {
    vec2 bent = at + 0.022 * (vec2(layered(at, ivec2(9), 3, 300u), layered(at, ivec2(9), 3, 301u)) - 0.5);
    float hair = 0.55 * noise(bent, ivec2(150, 26), 302u) + 0.45 * noise(bent, ivec2(230, 44), 303u);
    float tuft = layered(bent, ivec2(26, 12), 3, 304u);
    float tone = layered(at, ivec2(6), 4, 305u);
    return vec2(0.16 * hair + 0.12 * tuft, 0.5 + 0.17 * (hair - 0.5) + 0.12 * (tuft - 0.5) + 0.12 * (tone - 0.5));
}

vec2 polished(vec2 at) {
    float clouds = layered(at, ivec2(5), 5, 320u);
    float vein = crease(layered(at + 0.05 * (clouds - 0.5), ivec2(3), 4, 321u), 0.014);
    float grit = noise(at, ivec2(180), 322u);
    return vec2(0.03 * clouds, 0.5 + 0.22 * (clouds - 0.5) - 0.14 * vein + 0.07 * (grit - 0.5));
}

vec2 surfaceOf(uint kind, vec2 at) {
    switch (kind) {
        case DETAIL_ROCK:
            return rock(at);
        case DETAIL_SOIL:
            return soil(at);
        case DETAIL_SAND:
            return sand(at);
        case DETAIL_WOOD:
            return wood(at);
        case DETAIL_BARK:
            return bark(at);
        case DETAIL_CLAY:
            return clay(at);
        case DETAIL_METAL:
            return metal(at);
        case DETAIL_CLOTH:
            return cloth(at);
        case DETAIL_GRASS:
            return grass(at);
        case DETAIL_SNOW:
            return snow(at);
        case DETAIL_HIDE:
            return hide(at);
        case DETAIL_POLISHED:
            return polished(at);
        default:
            return vec2(0.0, 0.5);
    }
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    ivec2 slot = pixel / DETAIL_SIZE;
    uint kind = uint(slot.y) * pc.columns + uint(slot.x);
    vec2 at = (vec2(pixel % DETAIL_SIZE) + 0.5) / float(DETAIL_SIZE);
    float reach = 1.0 / float(DETAIL_SIZE);
    vec2 here = surfaceOf(kind, at);
    float slopeX = surfaceOf(kind, at + vec2(reach, 0.0)).x - surfaceOf(kind, at - vec2(reach, 0.0)).x;
    float slopeY = surfaceOf(kind, at + vec2(0.0, reach)).x - surfaceOf(kind, at - vec2(0.0, reach)).x;
    vec2 tilt = clamp(vec2(slopeX, slopeY) * 5.0, -1.0, 1.0);
    outDetail = vec4(clamp(here.y, 0.0, 1.0), 0.5 - 0.5 * tilt, clamp(0.5 + 1.2 * here.x, 0.0, 1.0));
}
