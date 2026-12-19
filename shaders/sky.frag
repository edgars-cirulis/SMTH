#version 450
#extension GL_GOOGLE_include_directive : require

#include "color.glsl"
#include "shared.glsl"
#include "sky_common.glsl"
#include "clouds.glsl"

// Mirrors Engine::Render::SkyPush.
layout(push_constant) uniform SkyPush {
    vec3 forward;
    float tanHalfFov;
    vec3 right;
    float aspect;
    vec3 up;
    float time;
    vec3 sunDirection;
    float padding;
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
const float STAR_DENSITY = 0.075;  // Share of cells holding a star at the middle of a cube face.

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
            // A cube face covers less of the sphere towards its corners; thin the stars out there to
            // keep their density even over the sky.
            vec2 cellFace = (vec2(cell) + 0.5) / STAR_GRID;
            float density = STAR_DENSITY * pow(1.0 + dot(cellFace, cellFace), -1.5) * 1.7;
            if (starHash(cell, faceId, 0u) > density)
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

// The moon with a phase: a lit ball with dark seas, seen from the earth. phase 0 is new, 0.5 is full.
vec3 moonColor(vec3 dir, vec3 moonDir, float phase) {
    float moonDot = dot(dir, moonDir);
    if (moonDot < 0.8)
        return vec3(0.0);
    vec3 side = normalize(cross(moonDir, vec3(0.0, 1.0, 0.1)));
    vec3 up = cross(side, moonDir);
    const float radius = 0.036;
    vec2 p = vec2(dot(dir, side), dot(dir, up)) / radius;
    float r2 = dot(p, p);

    // A soft glow around the moon, lit as much as the moon is.
    float phaseAngle = phase * 6.2831853;
    float lit = 0.5 - 0.5 * cos(phaseAngle);
    float halo = pow(max(moonDot, 0.0), 90.0) * 0.16 + max(pow(max(moonDot, 0.0), 14.0) - 0.044, 0.0) * 0.020;
    vec3 glow = vec3(0.60, 0.70, 1.0) * halo * (0.25 + 0.75 * lit);
    if (r2 >= 1.0)
        return glow;

    float z = sqrt(1.0 - r2);
    vec3 normal = vec3(p, z);
    vec3 toLight = vec3(sin(phaseAngle), 0.0, -cos(phaseAngle));
    float shade = smoothstep(-0.04, 0.10, dot(normal, toLight));
    float seas = fbm(p * 1.9 + 4.0);
    float craters = noise(p * 11.0 + 2.0);
    float albedo = 0.60 + 0.40 * smoothstep(0.38, 0.66, seas);
    albedo *= 0.90 + 0.18 * craters;
    float limb = 0.80 + 0.20 * z;
    vec3 surface = vec3(0.92, 0.94, 1.0) * albedo * limb * (shade * 2.2 + 0.045);
    float edge = smoothstep(1.0, 0.90, r2);
    return glow * (1.0 - edge) + surface * edge;
}

// Stars, rotating with the sky, and a faint Milky Way across them.
vec3 nightSky(vec3 dir, vec3 sunDir, float pixelAngle) {
    // Faded out below the horizon (see the last line).
    if (dir.y <= 0.0)
        return vec3(0.0);
    float angle = atan(sunDir.y, sunDir.x);
    float c = cos(angle);
    float s = sin(angle);
    vec3 turned = vec3(c * dir.x + s * dir.y, -s * dir.x + c * dir.y, dir.z);

    vec4 star = stars(turned, pixelAngle);
    vec3 color = star.rgb * star.a * 1.25;

    vec3 galaxyNormal = normalize(vec3(0.35, 0.55, 0.75));
    float distance = dot(turned, galaxyNormal);
    float band = exp(-distance * distance / (2.0 * 0.13 * 0.13));
    float cloudy = cloudNoise(turned * 5.5) * 0.55 + cloudNoise(turned * 12.0 + 3.7) * 0.30 + cloudNoise(turned * 27.0 + 8.1) * 0.15;
    float lanes = smoothstep(0.30, 0.62, cloudy);
    color += mix(vec3(0.40, 0.46, 0.70), vec3(0.75, 0.62, 0.55), cloudy) * band * (0.25 + 0.75 * lanes) * 0.085;
    return color * smoothstep(0.0, 0.18, dir.y);
}

void main() {
    vec2 uv = vec2(vNdc.x, -vNdc.y);
    vec3 dir = normalize(
        pc.forward +
        uv.x * pc.right * (pc.tanHalfFov * pc.aspect) +
        uv.y * pc.up * pc.tanHalfFov
    );
    float exposure = max(uFrame.sunColor.w, 0.0001);

    // Under the surface the sky is not visible at all.
    if (pc.underwater > 0.5) {
        vec3 deep = pc.underwaterColor * (0.55 + 0.45 * clamp(dir.y * 0.5 + 0.5, 0.0, 1.0));
        // Shafts of sunlight fan out from where the sun stands: water bends its beams towards the vertical.
        // Rays are noise around the beam's axis, so they stay put as the camera turns and ripple with time.
        vec3 sunDirection = normalize(pc.sunDirection);
        vec3 beam = normalize(vec3(sunDirection.x * 0.75, max(sunDirection.y, 0.15), sunDirection.z * 0.75));
        float alongBeam = dot(dir, beam);
        if (alongBeam > 0.0 && pc.dayAmount > 0.01) {
            vec3 sideways = dir - beam * alongBeam;
            vec3 e1 = normalize(cross(beam, vec3(0.0, 0.0, 1.0)));
            float angle = atan(dot(sideways, cross(beam, e1)), dot(sideways, e1));
            float rays = noise(vec2(angle * 4.0, pc.time * 0.08)) * 0.6 + noise(vec2(angle * 11.0 + 3.0, pc.time * 0.13)) * 0.4;
            float shaft = (0.25 + 0.75 * smoothstep(0.30, 0.85, rays)) * pow(alongBeam, 5.0) * smoothstep(-0.07, 0.03, normalize(pc.sunDirection).y);
            deep += pc.underwaterColor * (0.55 * shaft + 0.9 * pow(alongBeam, 40.0)) * pc.dayAmount;
        }
        outColor = vec4(toScene(deep * 0.88), 1.0);
        return;
    }

    // Width of one pixel as an angle, from how fast the NDC position changes per pixel.
    float tanHalfFovPerPixel = pc.tanHalfFov * length(vec2(dFdx(vNdc.y), dFdy(vNdc.y)));

    vec3 sdir = normalize(pc.sunDirection);
    vec3 mdir = normalize(pc.moonDirection);
    vec3 ro = uFrame.cameraPosition.xyz + uFrame.worldOrigin.xyz;

    vec3 sky = skyBaseColor(dir, sdir);

    // The sun: a hot disc, a bright glow around it and a wide warm haze.
    float sunDot = dot(dir, sdir);
    float sunVisible = smoothstep(-0.07, 0.03, sdir.y);
    vec3 sunTint = mix(vec3(1.0, 0.50, 0.22), vec3(1.0, 0.92, 0.78), smoothstep(0.0, 0.35, sdir.y));
    float sunAngle = acos(clamp(sunDot, -1.0, 1.0));
    const float sunRadius = 0.040;
    float disc = 1.0 - smoothstep(sunRadius * 0.92, sunRadius, sunAngle);
    float limb = 1.0 - 0.28 * pow(clamp(sunAngle / sunRadius, 0.0, 1.0), 2.0);
    float glow = exp(-sunAngle * 16.0) * 0.40 + exp(-sunAngle * 3.2) * 0.10 + max(sunDot, 0.0) * max(sunDot, 0.0) * 0.015;
    vec3 sunLight = sunTint * (disc * limb * 14.0 + glow) * sunVisible;

    // Night: stars, the Milky Way and the moon.
    vec3 night = vec3(0.0);
    if (pc.starVisibility > 0.002) {
        float pixelAngle = tanHalfFovPerPixel * pow(dot(dir, normalize(pc.forward)), 2.0);
        night += nightSky(dir, sdir, pixelAngle) * pc.starVisibility;
    }
    float moonPhase = fract(pc.time / 9600.0 + 0.62);
    night += moonColor(dir, mdir, moonPhase) * smoothstep(-0.04, 0.06, mdir.y);

    vec3 behind = sky + sunLight + night;

    // The one cloud layer (clouds.glsl) in front of everything: the same clouds that shade the ground and
    // show in the water.
    float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec4 clouds = cloudLayer(ro, dir, pc.time, 16, true, jitter);
    vec3 col = behind * clouds.a + clouds.rgb;

    outColor = vec4(toScene(col * exposure), 1.0);
}
