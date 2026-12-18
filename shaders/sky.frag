#version 450
#extension GL_GOOGLE_include_directive : require

#include "color.glsl"

// Mirrors Engine::Render::SkyPush.
layout(push_constant) uniform SkyPush {
    vec3 forward;
    float tanHalfFov;
    vec3 right;
    float aspect;
    vec3 up;
    float time;
    vec3 sunDirection;
    float manualSrgb;
    vec3 moonDirection;
    float starVisibility;
    vec3 zenith;
    float twilight;
    vec3 horizon;
    float dayAmount;
    vec3 underwaterColor;
    float underwater;
} pc;

layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 outColor;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 345.45));
    p += dot(p, p + 34.345);
    return fract(p.x * p.y);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    for (int i = 0; i < 5; ++i) {
        v += a * noise(p);
        p = p * 2.02 + vec2(17.0, 13.0);
        a *= 0.5;
    }
    return v;
}

uint pcg(uint v) {
    uint s = v * 747796405u + 2891336453u;
    uint w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (w >> 22u) ^ w;
}

// Integer hash, so the values stay well distributed however large the cell index is.
float starHash(ivec2 cell, int face, uint salt) {
    uint h = pcg(uint(cell.x + 4096) + pcg(uint(cell.y + 4096) + pcg(uint(face) + salt * 7919u)));
    return float(h) * (1.0 / 4294967296.0);
}

const float STAR_GRID = 56.0;      // Cells per cube face edge.
const float STAR_DENSITY = 0.065;  // Share of cells holding a star.

// Stars are Gaussian dots as wide as a pixel is. A dot narrower than that jumps from pixel to pixel
// when the camera turns, which reads as shimmering; a dot as wide as the pixel glides instead.
// They do not twinkle: the point is a steady sky.
vec4 stars(vec3 dir, float pixelAngle) {
    vec3 a = abs(dir);
    int axis = a.x > a.y && a.x > a.z ? 0 : (a.y > a.z ? 1 : 2);
    float major = axis == 0 ? dir.x : (axis == 1 ? dir.y : dir.z);
    vec2 face = axis == 0 ? dir.yz : (axis == 1 ? dir.xz : dir.xy);
    face /= abs(major);
    int faceId = axis + (major < 0.0 ? 3 : 0);

    vec2 grid = face * STAR_GRID;
    // A cube face stretches the sphere by up to about 3x towards its corners.
    float stretch = pow(1.0 + dot(face, face), 0.75);
    float sigma = max(0.85 * pixelAngle * STAR_GRID * stretch, 0.05);

    ivec2 base = ivec2(floor(grid));
    float energy = 0.0;
    vec3 tint = vec3(0.0);
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            ivec2 cell = base + ivec2(dx, dy);
            if (starHash(cell, faceId, 0u) > STAR_DENSITY)
                continue;
            vec2 center = vec2(cell) + 0.15 + 0.7 * vec2(starHash(cell, faceId, 1u), starHash(cell, faceId, 2u));
            vec2 delta = grid - center;
            float falloff = exp(-dot(delta, delta) / (2.0 * sigma * sigma));
            float size = starHash(cell, faceId, 3u);
            float brightness = 0.28 + 1.15 * size * size;
            vec3 colour = mix(vec3(0.70, 0.82, 1.0), vec3(1.0, 0.90, 0.74), starHash(cell, faceId, 4u));
            energy += falloff * brightness;
            tint += falloff * brightness * colour;
        }
    }
    return vec4(tint / max(energy, 1e-4), energy);
}

void main() {
    vec2 uv = vec2(vNdc.x, -vNdc.y);
    vec3 dir = normalize(
        pc.forward +
        uv.x * pc.right * (pc.tanHalfFov * pc.aspect) +
        uv.y * pc.up * pc.tanHalfFov
    );

    // Under the surface the sky is not visible at all.
    if (pc.underwater > 0.5) {
        vec3 deep = pc.underwaterColor * (0.55 + 0.45 * clamp(dir.y * 0.5 + 0.5, 0.0, 1.0));
        outColor = vec4(toSwapchain(deep * 0.88, pc.manualSrgb > 0.5), 1.0);
        return;
    }

    // Width of one pixel as an angle, from how fast the NDC position changes per pixel.
    float tanHalfFovPerPixel = pc.tanHalfFov * length(vec2(dFdx(vNdc.y), dFdy(vNdc.y)));

    vec3 sdir = normalize(pc.sunDirection);
    vec3 mdir = normalize(pc.moonDirection);
    float h = clamp(dir.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 sky = mix(pc.horizon, pc.zenith, pow(h, 1.55));

    // Sunrise and sunset glow on the side of the horizon where the sun is.
    float sunDot = clamp(dot(dir, sdir), 0.0, 1.0);
    vec2 flatDir = normalize(dir.xz + 1e-5);
    vec2 flatSun = normalize(sdir.xz + 1e-5);
    float towardSun = pow(clamp(dot(flatDir, flatSun), 0.0, 1.0), 3.0);
    float lowBand = 1.0 - smoothstep(0.0, 0.55, max(dir.y, 0.0));
    sky += vec3(1.05, 0.38, 0.12) * pc.twilight * towardSun * lowBand * 0.7;
    sky += vec3(0.30, 0.09, 0.05) * pc.twilight * pow(sunDot, 6.0);

    // Stars, hidden by daylight and near the horizon.
    float pixelAngle = tanHalfFovPerPixel * pow(dot(dir, normalize(pc.forward)), 2.0);
    vec4 star = stars(dir, pixelAngle);
    sky += star.rgb * star.a * pc.starVisibility * smoothstep(0.0, 0.18, dir.y) * 1.25;

    float sunCore = smoothstep(0.99935, 1.0, sunDot);
    float sunHalo = smoothstep(0.975, 1.0, sunDot) * 0.22;
    vec3 sunTint = mix(vec3(1.0, 0.55, 0.28), vec3(1.0, 0.90, 0.72), smoothstep(0.0, 0.3, sdir.y));
    float sunVisible = smoothstep(-0.06, 0.02, sdir.y);
    vec3 sunCol = sunTint * (sunCore * 3.2 + sunHalo) * sunVisible;
    sky += vec3(0.16, 0.12, 0.075) * pow(sunDot, 28.0) * sunVisible;

    // The moon is a disc with a soft glow and a few darker patches.
    float moonDot = clamp(dot(dir, mdir), 0.0, 1.0);
    float moonDisc = smoothstep(0.99955, 0.99975, moonDot);
    vec3 moonSide = normalize(cross(mdir, vec3(0.0, 1.0, 0.1)));
    vec3 moonUp = cross(moonSide, mdir);
    vec2 moonUv = vec2(dot(dir, moonSide), dot(dir, moonUp)) * 38.0;
    float patches = 0.78 + 0.22 * smoothstep(0.35, 0.7, fbm(moonUv * 2.3 + 4.0));
    vec3 moonCol = vec3(0.85, 0.9, 1.0) * (moonDisc * 2.1 * patches + pow(moonDot, 90.0) * 0.12 + pow(moonDot, 12.0) * 0.015);
    sky += moonCol * smoothstep(-0.03, 0.05, mdir.y);

    // Clouds only in a band above the horizon.
    float cloudMask = smoothstep(0.04, 0.20, dir.y) * (1.0 - smoothstep(0.68, 0.86, dir.y));
    vec2 p = dir.xz / max(0.22, dir.y + 0.30);
    p *= 0.38;
    p += vec2(pc.time * 0.01, pc.time * 0.006);
    float n = fbm(p);
    float clouds = smoothstep(0.58, 0.80, n) * cloudMask;

    float light = 0.62 + 0.38 * pow(clamp(dot(normalize(vec3(dir.x, 0.35, dir.z)), sdir), 0.0, 1.0), 8.0);
    vec3 cloudCol = mix(vec3(0.72, 0.80, 0.89), vec3(0.94, 0.91, 0.84), light);
    cloudCol = mix(cloudCol, vec3(1.0, 0.55, 0.34), pc.twilight * towardSun * 0.55);
    // At night they are only a faint silhouette against the stars.
    cloudCol *= mix(0.045, 1.0, pc.dayAmount);

    vec3 col = mix(sky, cloudCol, clouds * 0.72);
    col += sunCol;

    col = toSwapchain(col, pc.manualSrgb > 0.5);
    // Smooth gradients show bands in 8 bits; a little noise hides them.
    col += (hash21(gl_FragCoord.xy) - 0.5) / 255.0;

    outColor = vec4(col, 1.0);
}
