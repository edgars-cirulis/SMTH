#version 450
#extension GL_GOOGLE_include_directive : require

#include "color.glsl"
#include "shared.glsl"
#include "shadow_sampling.glsl"
#include "block_variation.glsl"
#include "fog.glsl"
#include "light.glsl"
#include "sky_common.glsl"
#include "clouds.glsl"

// Drawn after the opaque pass with alpha blending and without depth writes.
layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec3 vPosition;
layout(location = 2) in vec2 vLight;
layout(location = 3) in float vDepth;  // Blocks of water below this point, 0 at the shore.

layout(location = 0) out vec4 outColor;

const float WAVE_STRENGTH = 0.35;
const float DEPTH_CAP = 8.0;

// A wave component is only worth drawing while a pixel is much smaller than its wavelength; beyond
// that it turns into stripes. phase is how far the wave turns across one pixel, in radians.
float waveVisibility(float footprint, float waveNumber) {
    return 1.0 - smoothstep(0.35, 1.2, footprint * waveNumber);
}

// Slope of the surface at p: a few travelling waves, a finer ripple on top and a slow swell. footprint is
// the size of a pixel on the water in blocks; waves too fine for it are left out.
vec2 waveSlope(vec2 p, float t, float footprint) {
    vec2 slope = vec2(0.0);
    slope += vec2(0.80, 0.30) * cos(dot(p, vec2(0.80, 0.30)) * 1.9 + t * 1.25) * 0.30 * waveVisibility(footprint, 1.9);
    slope += vec2(-0.40, 0.90) * cos(dot(p, vec2(-0.40, 0.90)) * 3.1 + t * 1.85) * 0.20 * waveVisibility(footprint, 3.1);
    slope += vec2(0.70, -0.60) * cos(dot(p, vec2(0.70, -0.60)) * 5.3 - t * 2.35) * 0.11 * waveVisibility(footprint, 5.3);

    const float e = 0.05;
    vec2 q = p * 1.7 + vec2(t * 0.22, -t * 0.17);
    float n = valueNoise2(q);
    slope += vec2(valueNoise2(q + vec2(e, 0.0)) - n, valueNoise2(q + vec2(0.0, e)) - n) / e * 0.10 * waveVisibility(footprint, 6.0);

    // Small ripples that run with the wind and cross each other.
    float coarse = waveVisibility(footprint, 17.0);
    if (coarse > 0.01) {
        vec2 r = p * 5.5 + vec2(t * 0.55, t * 0.31);
        float m = valueNoise2(r);
        vec2 ripple = vec2(valueNoise2(r + vec2(e, 0.0)) - m, valueNoise2(r + vec2(0.0, e)) - m) / e * coarse;
        float finer = waveVisibility(footprint, 28.0);
        vec2 s = p * 9.0 + vec2(-t * 0.42, t * 0.63);
        float k = valueNoise2(s);
        ripple += vec2(valueNoise2(s + vec2(e, 0.0)) - k, valueNoise2(s + vec2(0.0, e)) - k) / e * finer;
        slope += ripple * 0.045;
    }
    return slope;
}

void main() {
    float time = uFrame.fogRange.w;
    float dayAmount = uFrame.fogRange.z;
    bool underwater = uFrame.fogColor.w > 0.5;

    vec3 toCamera = uFrame.cameraPosition.xyz - vPosition;
    float distanceToCamera = length(toCamera);
    vec3 V = toCamera / max(distanceToCamera, 1e-4);
    vec3 worldPosition = vPosition + uFrame.worldOrigin.xyz;

    vec3 faceNormal = normalize(vNormal);
    if (dot(faceNormal, V) < 0.0)
        faceNormal = -faceNormal;

    // Only the surface ripples; waves fade out with distance so they do not shimmer.
    bool surface = abs(faceNormal.y) > 0.9;
    vec3 N = faceNormal;
    if (surface) {
        float footprint = max(length(dFdx(worldPosition.xz)), length(dFdy(worldPosition.xz)));
        vec2 slope = waveSlope(worldPosition.xz, time, footprint);
        N = normalize(vec3(-slope.x * WAVE_STRENGTH, faceNormal.y, -slope.y * WAVE_STRENGTH));
    }

    float skyLevel = clamp(vLight.x, 0.0, 1.0);
    float skyBrightness = lightCurve(skyLevel);
    float blockBrightness = lightCurve(clamp(vLight.y, 0.0, 1.0));

    vec3 L = normalize(uFrame.sunDirection.xyz);
    float exposure = max(uFrame.sunColor.w, 0.0001);

    if (underwater) {
        // Seen from below: the surface is a dim mirror of the water itself.
        vec3 inside = underwaterFogColor(dayAmount) * 2.2;
        outColor = vec4(toScene(inside * exposure), 0.55);
        return;
    }

    float sunVisibility = sampleSunShadow(vPosition, faceNormal, L);
    // Every use of sunVisibility below is a product with it, so zero stays zero.
    if (skyBrightness > 0.02 && uFrame.sunDirection.w > 0.02 && sunVisibility > 0.0)
        sunVisibility *= cloudShadow(worldPosition, L, time);
    vec3 radiance = uFrame.sunColor.rgb * uFrame.sunDirection.w * sunExposure(skyLevel);

    float NoV = clamp(dot(N, V), 0.0, 1.0);
    float fresnel = 0.02 + 0.98 * pow(1.0 - NoV, 5.0);

    // The reflection: clear sky and the clouds in it. Under a roof or in a cave there is nothing to show.
    vec3 R = reflect(-V, N);
    R.y = abs(R.y);  // Below the horizon there is only the sky to show.
    vec3 reflection = vec3(0.0);
    if (skyBrightness > 0.02) {
        vec3 skyReflection = skyBaseColor(R, normalize(uFrame.sunDirection.xyz));
        float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        vec4 clouds = cloudLayer(worldPosition, R, time, 6, false, jitter);
        reflection = (skyReflection * clouds.a + clouds.rgb) * skyBrightness;
    }

    // Colour by depth: clear turquoise where it is shallow, deep blue where it is not.
    float depth = surface ? vDepth : DEPTH_CAP;
    float deepness = 1.0 - exp(-depth * 0.32);
    vec3 shallowTint = vec3(0.08, 0.50, 0.52);
    vec3 deepTint = vec3(0.025, 0.17, 0.38);
    vec3 tint = mix(shallowTint, deepTint, deepness);

    float upness = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 ambient = mix(uFrame.ambientGround.rgb, uFrame.ambientSky.rgb, upness) * skyBrightness +
                   BLOCK_LIGHT_COLOR * (BLOCK_LIGHT_INTENSITY * blockBrightness) + CAVE_AMBIENT;
    vec3 body = tint * (ambient * 0.34 + radiance * max(dot(N, L), 0.0) * sunVisibility * 0.18);

    // Light scattered in shallow water lifts it, so the shallows glow in the sun.
    body += shallowTint * radiance * sunVisibility * (1.0 - deepness) * 0.05;

    // A broad sheen plus a sharp glint of the light.
    vec3 H = normalize(V + L);
    float NoH = max(dot(N, H), 0.0);
    vec3 glint = radiance * (pow(NoH, 700.0) * 4.0 + pow(NoH, 60.0) * 0.20) * sunVisibility;

    vec3 color = mix(body, reflection, fresnel) + glint * (0.2 + fresnel);

    // Foam where the water laps the shore: a ragged line that breathes in and out.
    float foam = 0.0;
    if (surface) {
        vec2 foamCoord = worldPosition.xz * 2.6 + vec2(time * 0.30, -time * 0.21);
        float lace = valueNoise2(foamCoord) * 0.6 + valueNoise2(foamCoord * 2.3 + 4.0) * 0.4;
        float lap = 0.5 + 0.5 * sin(time * 1.1 + worldPosition.x * 0.35 + worldPosition.z * 0.27);
        float reach = 0.55 + 0.35 * lap;
        foam = (1.0 - smoothstep(reach - 0.30, reach + 0.10, vDepth + (lace - 0.5) * 0.9)) * smoothstep(0.25, 0.60, lace + 0.15);
        foam *= 1.0 - smoothstep(30.0, 90.0, distanceToCamera);
    }
    vec3 foamColor = vec3(0.92, 0.96, 1.0) * (ambient * 0.9 + radiance * sunVisibility * 0.28);
    color = mix(color, foamColor, foam * 0.85);

    color = mix(color, applyFog(color, distanceToCamera), mix(0.12, 1.0, skyBrightness));

    // Shallow water lets the bottom through; deep water hides it.
    float alpha = mix(0.34, 0.93, deepness);
    alpha = mix(alpha, 0.97, fresnel);
    alpha = clamp(alpha + length(glint) * 0.05, 0.0, 1.0);
    alpha = max(alpha, foam * 0.92);
    outColor = vec4(toScene(color * exposure), alpha);
}
