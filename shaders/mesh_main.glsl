#ifndef MESH_MAIN_GLSL
#define MESH_MAIN_GLSL

#include "color.glsl"
#include "shared.glsl"
#include "materials.glsl"
#include "shadow_sampling.glsl"
#include "block_variation.glsl"
#include "biome_tint.glsl"
#include "fog.glsl"
#include "light.glsl"
#include "clouds.glsl"
#include "volumetric.glsl"
#include "caustics.glsl"

#ifdef AVATAR
#include "avatar_math.glsl"

layout(location = 0) flat in vec3 vNormal;
layout(location = 2) centroid in vec3 vPosition;
layout(location = 3) flat in uint vTextureTile;
layout(location = 5) flat in vec2 vLight;
layout(location = 8) centroid in vec3 vLocalPosition;
layout(location = 9) flat in vec3 vLocalNormal;
layout(location = 10) flat in vec4 vRotation;

const vec2 vUv = vec2(0.0);
const float vVoxelAo = 1.0;
const float vSubmerged = 0.0;
#define FOOTPRINT_POSITION vLocalPosition
#else
layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec2 vUv;
layout(location = 2) centroid in vec3 vPosition;
layout(location = 3) flat in uint vTextureTile;
layout(location = 4) centroid in float vVoxelAo;
layout(location = 5) centroid in vec2 vLight;
layout(location = 6) flat in float vSubmerged;
layout(location = 7) in vec3 vPixelPosition;
#define FOOTPRINT_POSITION vPixelPosition
#endif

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

float reliefAmbient(vec3 n, vec3 faceN, vec3 sunDir) {
    vec3 skyDir = normalize(vec3(sunDir.x * 0.6, 1.0, sunDir.z * 0.6));
    float detail = clamp(dot(n, skyDir), -0.2, 1.0) * 0.7 + 0.55;
    float flat_ = clamp(dot(faceN, skyDir), -0.2, 1.0) * 0.7 + 0.55;
    return clamp(detail / flat_, 0.6, 1.5);
}

void main() {
    vec3 faceNormal = normalize(vNormal);
    vec3 world = vPosition + uFrame.worldOrigin.xyz;
    float footprint = max(length(dFdx(FOOTPRINT_POSITION)), length(dFdy(FOOTPRINT_POSITION)));
    vec3 V = normalize(uFrame.cameraPosition.xyz - vPosition);
    vec3 L = normalize(uFrame.sunDirection.xyz);
#ifdef AVATAR
    Surface surface = evaluateMaterial(vTextureTile, vLocalPosition, vLocalNormal, vUv, footprint, rotateByQuaternion(conjugate(vRotation), V),
                                       rotateByQuaternion(conjugate(vRotation), L), uFrame.fogRange.w);
    surface.normal = normalize(rotateByQuaternion(vRotation, surface.normal));
#else
    Surface surface = evaluateMaterial(vTextureTile, world, faceNormal, vUv, footprint, V, L, uFrame.fogRange.w);
#endif
    bool foliage = (surface.flags & MATERIAL_CUTOUT) != 0u;
    if (foliage && surface.alpha < 0.02)
        discard;
    vec3 painted = surface.albedo;
    if ((surface.flags & MATERIAL_BIOME_TINT) != 0u)
        painted = tintVegetation(painted, vPosition.xz + uFrame.worldOrigin.xz);
#ifdef AVATAR
    vec3 albedo = painted;
#else
    vec3 albedo = painted * blockColorVariation(world, faceNormal, vTextureTile);
#endif

    vec3 N = surface.normal;
    float roughness = clamp(surface.roughness, 0.04, 1.0);
    float metallic = surface.metallic;

    float openSky = smoothstep(0.80, 1.0, clamp(vLight.x, 0.0, 1.0));
    float wetness = uFrame.weather.z;
    float snowCover = uFrame.weather.w;
    if ((wetness > 0.002 || snowCover > 0.002) && openSky > 0.0) {
        float facing = smoothstep(0.35, 0.85, faceNormal.y);
        float wet = wetness * openSky * mix(0.55, 1.0, facing);
        albedo *= mix(1.0, 0.66, wet);
        roughness = mix(roughness, 0.14, wet * 0.8);
#ifndef AVATAR
        if (snowCover > 0.002 && !isPlantTile(vTextureTile)) {
            vec3 cell = floor(vPosition + uFrame.worldOrigin.xyz - faceNormal * 0.01);
            float luck = fract(sin(dot(cell.xz, vec2(12.9898, 78.233)) + cell.y * 3.1) * 43758.5453);
            float coat = facing * openSky * smoothstep(luck - 0.15, luck + 0.15, snowCover * 1.25);
            albedo = mix(albedo, vec3(0.86, 0.90, 0.96), coat);
            roughness = mix(roughness, 0.85, coat);
            metallic *= 1.0 - coat;
        }
#endif
    }

    vec3 H = normalize(V + L);
    float NoL = max(dot(N, L), 0.0);
    float NoV = max(dot(N, V), 0.0);
    float VoH = max(dot(V, H), 0.0);

    float skyLevel = clamp(vLight.x, 0.0, 1.0);
    float exposure = sunExposure(skyLevel);
    bool sunReaches = NoL > 0.0 && exposure > 0.01 && uFrame.sunDirection.w > 0.02;
    float sunVisibility = 0.0;
    if (sunReaches || uFrame.debugView != 0u)
        sunVisibility = sampleSunShadow(vPosition, faceNormal, L) * surface.selfShadow;

    if (uFrame.debugView == 1u) {
        outColor = vec4(cascadeColor(-(uFrame.view * vec4(vPosition, 1.0)).z), 1.0);
        return;
    }
    if (uFrame.debugView == 2u) {
        outColor = vec4(vec3(sunVisibility), 1.0);
        return;
    }

    float skyBrightness = lightCurve(skyLevel);
    float blockBrightness = lightCurve(clamp(vLight.y, 0.0, 1.0));
    if (sunReaches && sunVisibility > 0.0)
        sunVisibility *= cloudShadow(vPosition + uFrame.worldOrigin.xyz, L, uFrame.fogRange.w);

    vec3 radiance = uFrame.sunColor.rgb * uFrame.sunDirection.w * exposure;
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

    float upness = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 irradiance = mix(uFrame.ambientGround.rgb, uFrame.ambientSky.rgb, pow(upness, 0.90)) * skyBrightness * reliefAmbient(N, faceNormal, L);
    irradiance += BLOCK_LIGHT_COLOR * (BLOCK_LIGHT_INTENSITY * blockBrightness) + CAVE_AMBIENT;
    if (foliage) {
        float backlight = pow(max(dot(-N, L), 0.0), 2.0);
        irradiance = irradiance * 1.22 + radiance * (0.035 * backlight);
    }

    float occlusion = surface.occlusion;
    float voxelAo = clamp(vVoxelAo, 0.839, 1.0);
    color += (albedo / PI) * irradiance * (occlusion * voxelAo);
    color += F0 * 0.022 * (occlusion * mix(1.0, voxelAo, 0.20)) * max(skyBrightness, blockBrightness);

    if (surface.glow > 0.0)
        color = color * (1.0 - min(surface.glow, 1.0)) + albedo * (2.4 * surface.glow);

    vec3 toFragment = vPosition - uFrame.cameraPosition.xyz;
    float fragmentDistance = length(toFragment);
    vec3 fogged = applyFog(color, toFragment);
    color = mix(color, fogged, mix(0.12, 1.0, skyBrightness));
    color = applyAir(color, toFragment / max(fragmentDistance, 1e-4), fragmentDistance, mix(0.10, 1.0, skyBrightness),
                     interleavedGradientNoise(gl_FragCoord.xy));
    color *= max(uFrame.sunColor.w, 0.0001);

    outColor = vec4(toScene(color), foliage ? surface.alpha : 1.0);
}

#endif
