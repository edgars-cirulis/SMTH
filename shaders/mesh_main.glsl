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
#include "caustics.glsl"
#include "surface_data.glsl"
#include "lamps.glsl"

#ifdef AVATAR
#include "avatar_math.glsl"

layout(location = 0) flat in vec3 vNormal;
layout(location = 2) centroid in vec3 vPosition;
layout(location = 3) flat in uint vTextureTile;
layout(location = 5) flat in vec2 vLight;
layout(location = 8) centroid in vec3 vLocalPosition;
layout(location = 9) flat in vec3 vLocalNormal;
layout(location = 10) flat in vec4 vRotation;
layout(location = 11) flat in vec4 vTint;
layout(location = 12) centroid in vec3 vBox;
layout(location = 13) flat in vec4 vHalfSize;
layout(location = 14) flat in vec3 vForm;

layout(depth_greater) out float gl_FragDepth;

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
layout(location = 1) out vec4 outData;

const float PI = 3.14159265359;
#ifdef AVATAR
const float SMALLEST_COVERAGE = 0.5;
#else
const float SMALLEST_COVERAGE = 0.02;
#endif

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

#ifdef AVATAR
const int ROUNDING_STEPS = 14;

bool enterRoundedBox(vec3 start, vec3 dir, vec3 halfSize, float radius, out float travelled, out vec3 normal) {
    vec3 inner = halfSize - radius;
    travelled = 0.0;
    normal = vec3(0.0);
    for (int i = 0; i < ROUNDING_STEPS; ++i) {
        vec3 at = start + dir * travelled;
        vec3 beyond = max(abs(at) - inner, 0.0);
        float gap = length(beyond) - radius;
        if (gap < 0.02 * radius) {
            normal = normalize(beyond * sign(at) + 1e-5);
            return true;
        }
        travelled += gap;
        if (any(greaterThan(abs(at) * sign(at * dir), halfSize + 0.001)))
            return false;
    }
    return false;
}
#endif

void main() {
    vec3 faceNormal = normalize(vNormal);
#ifdef AVATAR
    vec3 position = vPosition;
    vec3 localPosition = vLocalPosition;
    vec3 roundNormal = vLocalNormal;
    gl_FragDepth = gl_FragCoord.z;
    if (vHalfSize.w > 0.0) {
        vec3 dir = normalize(vPosition - uFrame.cameraPosition.xyz);
        vec3 localDir = rotateByQuaternion(conjugate(vRotation), dir);
        float travelled;
        if (!enterRoundedBox(vBox, localDir, vHalfSize.xyz, vHalfSize.w, travelled, roundNormal))
            discard;
        position += dir * (travelled * vForm.x);
        localPosition += localDir * (travelled * vForm.y / 16.0);
        faceNormal = rotateByQuaternion(vRotation, roundNormal);
        vec4 clip = uFrame.proj * (uFrame.view * vec4(position, 1.0));
        gl_FragDepth = max(vForm.z * clip.z / clip.w, gl_FragCoord.z);
    }
#else
    vec3 position = vPosition;
#endif
    vec3 world = position + uFrame.worldOrigin.xyz;
    vec3 across = dFdx(FOOTPRINT_POSITION);
    vec3 down = dFdy(FOOTPRINT_POSITION);
    vec3 V = normalize(uFrame.cameraPosition.xyz - position);
    vec3 L = normalize(uFrame.sunDirection.xyz);
    vec3 foliageTint = materialHas(vTextureTile, MATERIAL_BIOME_TINT) ? biomeFactor(world.xz, TINT_PLANTS) : vec3(1.0);
#ifdef AVATAR
    Surface surface = evaluateMaterial(vTextureTile, localPosition, vLocalNormal, vUv, across, down, rotateByQuaternion(conjugate(vRotation), V),
                                       rotateByQuaternion(conjugate(vRotation), L), uFrame.fogRange.w, foliageTint);
    surface.normal = normalize(rotateByQuaternion(vRotation, roundNormal + surface.normal - vLocalNormal));
#else
    Surface surface = evaluateMaterial(vTextureTile, position, faceNormal, vUv, across, down, V, L, uFrame.fogRange.w, foliageTint);
#endif
#ifdef SOLID_ONLY
    const bool foliage = false;
#else
    bool foliage = (surface.flags & MATERIAL_CUTOUT) != 0u;
    if (foliage && surface.alpha < SMALLEST_COVERAGE)
        discard;
#endif
#ifdef AVATAR
    vec3 albedo = mix(surface.albedo, vTint.rgb * vTint.rgb, vTint.a);
#else
    uint blockHash = hashBlock(ivec3(floor(world - faceNormal * 0.5)));
    vec3 albedo = surface.albedo * blockColorVariation(blockHash, world.xz, (surface.flags & MATERIAL_PATCHY) != 0u);
#endif

    vec3 N = surface.normal;
    float roughness = clamp(surface.roughness, 0.04, 1.0);
    float metallic = surface.metallic;

    float openSky = smoothstep(0.80, 1.0, clamp(vLight.x, 0.0, 1.0));
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float wetness = uFrame.weather.z;
    float snowCover = uFrame.weather.w;
    if ((wetness > 0.002 || snowCover > 0.002) && openSky > 0.0) {
        float facing = smoothstep(0.35, 0.85, faceNormal.y);
        float wet = wetness * openSky * mix(0.55, 1.0, facing);
        float porous = (1.0 - metallic) * smoothstep(0.25, 0.80, roughness);
        albedo *= mix(1.0, 0.58, wet * porous);
        roughness = mix(roughness, 0.30, wet * 0.75);
#ifndef AVATAR
        if (facing > 0.0 && !isPlantTile(vTextureTile)) {
            float basin = valueNoise2(world.xz * 0.31) * 0.62 + valueNoise2(world.xz * 0.93 + 7.0) * 0.38 + (surface.depth - 0.5) * 0.16;
            float shore = mix(1.05, 0.55, wetness) + 0.18 * (1.0 - surface.pools);
            float puddle = step(0.01, surface.pools) * facing * openSky * smoothstep(shore, shore + 0.07, basin) * (1.0 - snowCover);
            albedo *= mix(1.0, 0.70, puddle);
            roughness = mix(roughness, 0.045, puddle);
            N = normalize(mix(N, faceNormal, puddle));
            surface.occlusion = mix(surface.occlusion, 1.0, puddle);
            surface.selfShadow = mix(surface.selfShadow, 1.0, puddle);
            float luck = 0.15 + 0.85 * hashToUnit(blockHash);
            float coat = facing * openSky * smoothstep(luck - 0.15, luck + 0.15, snowCover * 1.25);
            albedo = mix(albedo, vec3(0.86, 0.90, 0.96), coat);
            roughness = mix(roughness, 0.85, coat);
            metallic *= 1.0 - coat;
        }
#endif
        F0 = mix(vec3(0.04), albedo, metallic);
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
        sunVisibility = sampleSunShadow(position, faceNormal, L) * surface.selfShadow;

    outData = vec4(0.0);
    if (uFrame.debugView == 1u) {
        outColor = vec4(cascadeColor(-(uFrame.view * vec4(position, 1.0)).z), 1.0);
        return;
    }
    if (uFrame.debugView == 2u) {
        outColor = vec4(vec3(sunVisibility), 1.0);
        return;
    }

    float skyBrightness = lightCurve(skyLevel);
    float blockBrightness = lightCurve(clamp(vLight.y, 0.0, 1.0));
    if (sunReaches && sunVisibility > 0.0)
        sunVisibility *= cloudShadow(world, L);

    vec3 radiance = uFrame.sunColor.rgb * uFrame.sunDirection.w * exposure;
    float water = max(vSubmerged - 1.0, 0.0);
    vec2 onSurface = world.xz + L.xz / max(L.y, 0.25) * water;
    float causticFootprint = max(length(dFdx(onSurface)), length(dFdy(onSurface)));
    if (vSubmerged > 0.5 && NoL > 0.0 && sunVisibility > 0.0) {
        float net = causticLight(onSurface, uFrame.fogRange.w, causticFootprint);
        radiance *= exp(-water * vec3(0.26, 0.10, 0.07)) * mix(1.0, net, 1.0 - 0.12 * water);
    }
    vec3 F = fresnelSchlick(VoH, F0);
    vec3 specular = distributionGGX(N, H, roughness) * geometrySmith(NoV, NoL, roughness) * F /
                    max(4.0 * NoV * NoL, 1e-6);
    vec3 diffuse = (vec3(1.0) - F) * (1.0 - metallic) * albedo / PI;
    vec3 color = (diffuse + specular) * radiance * NoL * sunVisibility;

    float upness = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 irradiance = mix(uFrame.ambientGround.rgb, uFrame.ambientSky.rgb, pow(upness, 0.90)) * skyBrightness;
    irradiance += blockLightColor(clamp(vLight.y, 0.0, 1.0)) * (BLOCK_LIGHT_INTENSITY * blockBrightness) + CAVE_AMBIENT;
    if (foliage) {
        float backlight = pow(max(dot(-N, L), 0.0), 2.0);
        irradiance = irradiance * 1.22 + radiance * (0.035 * backlight);
    }

    LampLight lamps = lampLight(position, N, V, clamp(vLight.y, 0.0, 1.0), roughness, F0, foliage);
    color += lamps.diffuse * albedo * ((1.0 - metallic) / PI) + lamps.specular;

    float occlusion = surface.occlusion;
    float voxelAo = clamp(vVoxelAo, 0.839, 1.0);
    vec3 ambientLight = (albedo / PI) * irradiance * (occlusion * voxelAo);
    color += ambientLight;

    float ambientShare = dot(ambientLight, vec3(0.2126, 0.7152, 0.0722)) / max(dot(color, vec3(0.2126, 0.7152, 0.0722)), 1e-4);
#ifdef AVATAR
    if (vForm.z < 1.0)
        surface.glow *= 0.35;
#endif
    if (surface.glow > 0.0) {
        color = color * (1.0 - min(surface.glow, 1.0)) + albedo * (2.4 * surface.glow);
        ambientShare *= 1.0 - min(surface.glow, 1.0);
    }

    color = mix(color, applyFog(color, position - uFrame.cameraPosition.xyz), mix(0.12, 1.0, skyBrightness));
    color *= max(uFrame.sunColor.w, 0.0001);

    outColor = vec4(toScene(color), foliage ? surface.alpha : 1.0);
#ifdef AVATAR
    outData = vec4(0.0);
#else
    vec3 reflectance = F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(1.0 - NoV, 5.0);
    outData = packSurface(ambientShare, dot(reflectance, vec3(0.2126, 0.7152, 0.0722)) * occlusion, roughness, skyBrightness);
#endif
}

#endif
