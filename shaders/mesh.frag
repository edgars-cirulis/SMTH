#version 450
#extension GL_GOOGLE_include_directive : require

#include "color.glsl"
#include "shared.glsl"
#include "atlas_sampling.glsl"
#include "shadow_sampling.glsl"
#include "block_variation.glsl"
#include "fog.glsl"
#include "light.glsl"
#include "clouds.glsl"
#include "caustics.glsl"

layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec2 vUv;
layout(location = 2) in vec3 vPosition;
layout(location = 3) in vec3 vTangent;
layout(location = 4) flat in uint vTextureTile;
layout(location = 5) in float vVoxelAo;
layout(location = 6) in vec2 vLight;
layout(location = 7) flat in float vSubmerged;  // 0, or 1 + the blocks of water over the face (see VoxelVertex).

layout(location = 0) out vec4 outColor;

const float PI = 3.14159265359;

float distributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NoH = max(dot(N, H), 0.0);
    float denominator = NoH * NoH * (a2 - 1.0) + 1.0;
    return a2 / max(PI * denominator * denominator, 1e-6);
}

float geometrySchlickGGX(float NoX, float roughness) {
    float k = (roughness + 1.0) * (roughness + 1.0) / 8.0;
    return NoX / max(NoX * (1.0 - k) + k, 1e-6);
}

float geometrySmith(float NoV, float NoL, float roughness) {
    return geometrySchlickGGX(NoV, roughness) * geometrySchlickGGX(NoL, roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 cascadeColor(float viewDepth) {
    const vec3 colors[4] = vec3[4](
        vec3(1.0, 0.12, 0.12), vec3(0.12, 1.0, 0.12), vec3(0.12, 0.35, 1.0), vec3(1.0, 0.85, 0.12));
    return colors[cascadeForDepth(viewDepth)];
}

void main() {
    vec4 baseTexel = sampleVoxelAtlas(tBaseColor, vUv, vTextureTile);
    bool foliage = isCutoutTile(vTextureTile);
    // The pipeline turns this alpha into multisample coverage, which smooths the
    // edges of the leaves. Fully empty texels are dropped early; shadow.frag
    // uses a hard 0.5 test, so light falls through the holes.
    if (foliage && baseTexel.a < 0.02)
        discard;
    vec3 faceNormal = normalize(vNormal);
    vec3 albedo = baseTexel.rgb * blockColorVariation(vPosition + uFrame.worldOrigin.xyz, faceNormal, vTextureTile);

    vec3 tangent = normalize(vTangent - faceNormal * dot(faceNormal, vTangent));
    mat3 tangentFrame = mat3(tangent, cross(faceNormal, tangent), faceNormal);
    vec3 N = normalize(tangentFrame * (sampleVoxelAtlas(tNormal, vUv, vTextureTile).xyz * 2.0 - 1.0));

    vec2 roughMetal = sampleVoxelAtlas(tMetalRough, vUv, vTextureTile).gb;
    float roughness = clamp(roughMetal.x, 0.04, 1.0);
    float metallic = roughMetal.y;

    vec3 V = normalize(uFrame.cameraPosition.xyz - vPosition);
    vec3 L = normalize(uFrame.sunDirection.xyz);
    vec3 H = normalize(V + L);
    float NoL = max(dot(N, L), 0.0);
    float NoV = max(dot(N, V), 0.0);
    float VoH = max(dot(V, H), 0.0);

    // The face normal drives the shadow bias: normal maps must not move the
    // receiver.
    float sunVisibility = sampleSunShadow(vPosition, faceNormal, L);

    // F8 diagnostics.
    if (uFrame.debugView == 1u) {
        outColor = vec4(cascadeColor(-(uFrame.view * vec4(vPosition, 1.0)).z), 1.0);
        return;
    }
    if (uFrame.debugView == 2u) {
        outColor = vec4(vec3(sunVisibility), 1.0);
        return;
    }

    // Light levels of the voxel. Sky light follows the time of day through the
    // ambient colours; block light does not.
    float skyLevel = clamp(vLight.x, 0.0, 1.0);
    float skyBrightness = lightCurve(skyLevel);
    float blockBrightness = lightCurve(clamp(vLight.y, 0.0, 1.0));
    float exposure = sunExposure(skyLevel);
    // Clouds throw their shadows on ground that is open to the sky.
    // Where no sunlight arrives anyway, because the surface faces away or is in the map's shadow, the
    // product below is zero whatever the cloud shadow is.
    if (exposure > 0.01 && uFrame.sunDirection.w > 0.02 && NoL > 0.0 && sunVisibility > 0.0)
        sunVisibility *= cloudShadow(vPosition + uFrame.worldOrigin.xyz, L, uFrame.fogRange.w);

    vec3 radiance = uFrame.sunColor.rgb * uFrame.sunDirection.w * exposure;
    // Under water the sun is dimmed, and tinted green-blue, by the water over it, and the waves of the surface
    // gather what is left into moving bright nets. The pattern is the one on the surface along the sunbeam.
    // (The derivatives are taken outside the branch: they are only defined where every pixel of a quad runs them.)
    float water = max(vSubmerged - 1.0, 0.0);
    vec2 onSurface = vPosition.xz + uFrame.worldOrigin.xz + L.xz / max(L.y, 0.25) * water;
    float causticFootprint = max(length(dFdx(onSurface)), length(dFdy(onSurface)));
    if (vSubmerged > 0.5 && NoL > 0.0 && sunVisibility > 0.0) {
        float net = causticLight(onSurface, uFrame.fogRange.w, causticFootprint);
        radiance *= exp(-water * vec3(0.26, 0.10, 0.07)) * mix(1.0, net, 1.0 - 0.12 * water);
    }
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 F = fresnelSchlick(VoH, F0);
    vec3 specular = distributionGGX(N, H, roughness) * geometrySmith(NoV, NoL, roughness) * F /
                    max(4.0 * NoV * NoL, 1e-6);
    vec3 diffuse = (vec3(1.0) - F) * (1.0 - metallic) * albedo / PI;
    vec3 color = (diffuse + specular) * radiance * NoL * sunVisibility;

    // Hemisphere fill: warm-grey bounce from below, cool sky from above.
    float upness = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 irradiance = mix(uFrame.ambientGround.rgb, uFrame.ambientSky.rgb, pow(upness, 0.90)) * skyBrightness;
    irradiance += BLOCK_LIGHT_COLOR * (BLOCK_LIGHT_INTENSITY * blockBrightness) + CAVE_AMBIENT;
    if (foliage) {
        float backlight = pow(max(dot(-N, L), 0.0), 2.0);
        irradiance = irradiance * 1.22 + radiance * (0.035 * backlight);
    }

    // Per-corner voxel AO from the mesher darkens indirect light only.
    float occlusion = sampleVoxelAtlas(tOcclusion, vUv, vTextureTile).r;
    float voxelAo = clamp(vVoxelAo, 0.839, 1.0);
    color += (albedo / PI) * irradiance * (occlusion * voxelAo);
    color += F0 * 0.022 * (occlusion * mix(1.0, voxelAo, 0.20)) * max(skyBrightness, blockBrightness);

    // Glowstone is its own light source. Aether crystal ore glows only where the crystals are (the bright cyan
    // texels); the stone around them is lit like any other stone.
    if (isEmissiveTile(vTextureTile)) {
        float glow = vTextureTile == 68u ? smoothstep(0.04, 0.22, min(albedo.g, albedo.b) - albedo.r) : 1.0;
        color = mix(color, albedo * (2.4 + 0.5 * occlusion), glow);
    }

    // Fog is applied to linear HDR colour, before exposure and tone mapping (the latter
    // happens in composite.frag). Under
    // a roof the air is not lit by the sky, so the fog hardly shows.
    vec3 fogged = applyFog(color, length(vPosition - uFrame.cameraPosition.xyz));
    color = mix(color, fogged, mix(0.12, 1.0, skyBrightness));
    color *= max(uFrame.sunColor.w, 0.0001);

    outColor = vec4(toScene(color), foliage ? baseTexel.a : 1.0);
}
