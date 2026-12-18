#version 450
#extension GL_GOOGLE_include_directive : require

#include "color.glsl"
#include "shared.glsl"
#include "fog.glsl"
#include "light.glsl"

// Mirrors Engine::Render::FarPush.
layout(push_constant) uniform FarPush {
    vec4 loadedRect;
    vec2 tileOffset;
    vec2 padding;
} pc;

layout(location = 0) in vec3 vPosition;
layout(location = 1) in vec4 vColor;
layout(location = 2) in vec2 vNormalXZ;

layout(location = 0) out vec4 outColor;

const float PI = 3.14159265359;

void main() {
    // The chunks draw their own area, with textures and shadows.
    if (all(greaterThanEqual(vPosition.xz, pc.loadedRect.xy)) && all(lessThan(vPosition.xz, pc.loadedRect.zw)))
        discard;

    vec3 N = normalize(vec3(vNormalXZ.x, sqrt(max(1.0 - dot(vNormalXZ, vNormalXZ), 1e-3)), vNormalXZ.y));
    vec3 L = normalize(uFrame.sunDirection.xyz);
    vec3 V = normalize(uFrame.cameraPosition.xyz - vPosition);

    // The sky is open up here, so the light of the sky is at its full level.
    float skyBrightness = lightCurve(1.0);
    vec3 radiance = uFrame.sunColor.rgb * uFrame.sunDirection.w * sunExposure(1.0);
    vec3 irradiance = mix(uFrame.ambientGround.rgb, uFrame.ambientSky.rgb, pow(clamp(N.y * 0.5 + 0.5, 0.0, 1.0), 0.90)) * skyBrightness;

    vec3 albedo = srgbToLinear(vColor.rgb);
    vec3 land = (albedo / PI) * (radiance * max(dot(N, L), 0.0) + irradiance);

    // Water, in the manner of water.frag but without the waves: a dark body under a sky mirror.
    float fresnel = 0.02 + 0.98 * pow(1.0 - clamp(V.y, 0.0, 1.0), 5.0);
    vec3 reflection = mix(uFrame.skyHorizon.rgb, uFrame.skyZenith.rgb, clamp(V.y * 1.5, 0.0, 1.0)) * skyBrightness;
    vec3 tint = vec3(0.03, 0.21, 0.40);
    vec3 body = tint * (irradiance * 0.28 + radiance * max(L.y, 0.0) * 0.16);
    vec3 water = mix(body, reflection, fresnel);

    vec3 color = mix(water, land, vColor.a);
    color = applyFog(color, length(vPosition - uFrame.cameraPosition.xyz));
    color *= max(uFrame.sunColor.w, 0.0001);
    outColor = vec4(toScene(color), 1.0);
}
