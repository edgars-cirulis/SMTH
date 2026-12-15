#version 450

#include "shared.glsl"

layout(location = 0) in vec3 vNrm;
layout(location = 1) in vec2 vUv;
layout(location = 2) in vec3 vPosW;
layout(location = 3) in vec4 vTangent;
layout(location = 4) in vec4 vColor;
layout(location = 5) flat in uint vTextureTile;
layout(location = 6) in float vVoxelAo;



layout(location = 0) out vec4 outColor;



const float PI = 3.14159265359;

float DistributionGGX(vec3 N, vec3 H, float roughness) {
    float a  = roughness * roughness;
    float a2 = a * a;
    float NoH = max(dot(N, H), 0.0);
    float NoH2 = NoH * NoH;
    float denom = (NoH2 * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 1e-6);
}

float GeometrySchlickGGX(float NoV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0; 
    return NoV / max(NoV * (1.0 - k) + k, 1e-6);
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    float NoV = max(dot(N, V), 0.0);
    float NoL = max(dot(N, L), 0.0);
    float ggxV = GeometrySchlickGGX(NoV, roughness);
    float ggxL = GeometrySchlickGGX(NoL, roughness);
    return ggxV * ggxL;
}

vec3 FresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 acesTonemap(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec2 voxelAtlasUv(vec2 repeatingTileUv, uint tileIndex) {
    // Tile identity is a flat integer vertex attribute, independent of the
    // repeating local UVs. This keeps large greedy quads on one atlas tile.
    const float grid = 4.0;
    const float tileSize = 16.0;
    vec2 tile = vec2(float(tileIndex % 4u), float(tileIndex / 4u));
    vec2 local = fract(repeatingTileUv);
    local = (local * (tileSize - 2.0) + 1.0) / tileSize;
    return (tile + local) / grid;
}

float compareShadowTexel(int cascade, ivec2 texel, ivec2 mapSize, float referenceDepth) {
    // Treat any tap outside the map as lit. The caller validates the complete
    // filter footprint, so this is a final guard against integer edge rounding.
    if (any(lessThan(texel, ivec2(0))) || any(greaterThanEqual(texel, mapSize)))
        return 1.0;

    float storedDepth = 1.0;
    if (cascade == 0) storedDepth = texelFetch(tShadowMaps[0], texel, 0).r;
    else if (cascade == 1) storedDepth = texelFetch(tShadowMaps[1], texel, 0).r;
    else if (cascade == 2) storedDepth = texelFetch(tShadowMaps[2], texel, 0).r;
    else storedDepth = texelFetch(tShadowMaps[3], texel, 0).r;
    return referenceDepth <= storedDepth ? 1.0 : 0.0;
}

float sampleBilinearShadowCompare(int cascade, vec2 uv, float referenceDepth) {
    // Bilinear PCF interpolates four depth comparisons, not four raw depths.
    // This provides sub-texel edge smoothing while retaining the fine binary
    // leaf silhouette stored by the alpha-tested shadow pass.
    ivec2 mapSize = textureSize(tShadowMaps[cascade], 0);
    vec2 texelPosition = uv * vec2(mapSize) - 0.5;
    ivec2 baseTexel = ivec2(floor(texelPosition));
    vec2 fraction = fract(texelPosition);

    float c00 = compareShadowTexel(cascade, baseTexel, mapSize, referenceDepth);
    float c10 = compareShadowTexel(cascade, baseTexel + ivec2(1, 0), mapSize, referenceDepth);
    float c01 = compareShadowTexel(cascade, baseTexel + ivec2(0, 1), mapSize, referenceDepth);
    float c11 = compareShadowTexel(cascade, baseTexel + ivec2(1, 1), mapSize, referenceDepth);
    return mix(mix(c00, c10, fraction.x), mix(c01, c11, fraction.x), fraction.y);
}

float sampleCascadeShadow(vec3 worldPos, vec3 geometricNormal, vec3 L, int cascade, out bool valid) {
    vec3 N = normalize(geometricNormal);
    float noL = clamp(dot(N, normalize(L)), 0.0, 1.0);
    float slope = sqrt(max(1.0 - noL * noL, 0.0)) / max(noL, 0.20);
    // Receiver normal offset complements the caster-side rasterizer bias.
    float normalBiasWorld = clamp(0.008 + 0.004 * slope, 0.008, 0.022);
    vec3 biasedWorldPos = worldPos + N * normalBiasWorld;

    mat4 lightViewProj = uLight.cascadeViewProj[cascade];
    vec4 clip = lightViewProj * vec4(biasedWorldPos, 1.0);
    if (clip.w <= 0.0) {
        valid = false;
        return 1.0;
    }

    vec3 proj = clip.xyz / clip.w;
    vec2 uv = proj.xy * 0.5 + 0.5;
    ivec2 mapSize = textureSize(tShadowMaps[cascade], 0);
    vec2 shadowTexel = 1.0 / vec2(mapSize);

    // A compact 3x3 tent of bilinear comparison samples. Its support is only
    // about 2.5 texels, substantially tighter than the old 5x5 box of nearest
    // comparisons. Thin alpha-tested foliage keeps its silhouette while edges
    // receive sub-texel smoothing.
    const float kPcfOffsets[3] = float[3](-0.75, 0.0, 0.75);
    const float kPcfWeights[3] = float[3](1.0, 2.0, 1.0);
    const float kFilterGuardTexels = 1.75;
    vec2 safeMargin = kFilterGuardTexels * shadowTexel;
    valid = proj.z > 0.0 && proj.z < 1.0 &&
            all(greaterThanEqual(uv, safeMargin)) &&
            all(lessThanEqual(uv, vec2(1.0) - safeMargin));
    if (!valid)
        return 1.0;

    float cascadeDepthRange = max(uLight.cascadeDepthRanges[cascade], 1.0);
    const float depthBiasWorld = 0.004;
    float referenceDepth = proj.z - depthBiasWorld / cascadeDepthRange;

    float visibility = 0.0;
    float weightSum = 0.0;
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 3; ++x) {
            vec2 sampleUv = uv + vec2(kPcfOffsets[x], kPcfOffsets[y]) * shadowTexel;
            float visibilityTap = sampleBilinearShadowCompare(cascade, sampleUv, referenceDepth);
            float weight = kPcfWeights[x] * kPcfWeights[y];
            visibility += visibilityTap * weight;
            weightSum += weight;
        }
    }
    return visibility / max(weightSum, 1.0);
}

float sampleSunShadow(vec3 worldPos, vec3 N, vec3 L) {
    float viewDepth = -(uCamera.view * vec4(worldPos, 1.0)).z;

    if (viewDepth <= 0.0 || viewDepth > uLight.cascadeSplits.w)
        return 1.0;

    int cascade = 0;
    if (viewDepth > uLight.cascadeSplits.x) cascade = 1;
    if (viewDepth > uLight.cascadeSplits.y) cascade = 2;
    if (viewDepth > uLight.cascadeSplits.z) cascade = 3;

    bool currentValid = false;
    float currentVisibility = sampleCascadeShadow(worldPos, N, L, cascade, currentValid);

    // A receiver near a map edge can fall outside one cascade after the
    // texel-sized PCF guard is applied. Never blend an invalid next-map sample
    // (which would incorrectly be interpreted as fully lit). Fall back to an
    // adjacent valid map if the selected map does not cover this receiver.
    if (!currentValid) {
        if (cascade < 3) {
            bool nextValid = false;
            float nextVisibility = sampleCascadeShadow(worldPos, N, L, cascade + 1, nextValid);
            if (nextValid)
                return nextVisibility;
        }
        if (cascade > 0) {
            bool previousValid = false;
            float previousVisibility = sampleCascadeShadow(worldPos, N, L, cascade - 1, previousValid);
            if (previousValid)
                return previousVisibility;
        }
        return 1.0;
    }

    // Blend only when both maps fully cover the receiver and the complete PCF
    // footprint. This prevents a map boundary from becoming a screen-space band.
    if (cascade < 3 && uLight.cascadeBlendParams.y > 0.001) {
        float intervalStart = (cascade == 0)
            ? uLight.cascadeBlendParams.x
            : uLight.cascadeSplits[cascade - 1];
        float intervalEnd = uLight.cascadeSplits[cascade];
        float intervalLength = max(intervalEnd - intervalStart, 0.001);
        float blendStart = intervalEnd -
            intervalLength * clamp(uLight.cascadeBlendParams.y, 0.01, 0.35);

        if (viewDepth > blendStart) {
            bool nextValid = false;
            float nextVisibility = sampleCascadeShadow(worldPos, N, L, cascade + 1, nextValid);
            if (nextValid) {
                float blend = smoothstep(blendStart, intervalEnd, viewDepth);
                currentVisibility = mix(currentVisibility, nextVisibility, blend);
            }
        }
    }

    return currentVisibility;
}

void main() {
    
    vec3 N = normalize(vNrm);
    vec3 T = normalize(vTangent.xyz);

    // glTF doubleSided materials must shade their back faces with the
    // normal reversed. The renderer currently keeps one no-cull pipeline
    // for all materials, so apply the glTF rule in the fragment stage.
    if (!gl_FrontFacing && uMaterial.surfaceParams.z > 0.5) {
        N = -N;
    }
    
    T = normalize(T - N * dot(N, T));
    vec3 B = cross(N, T) * vTangent.w;
    mat3 TBN = mat3(T, B, N);

    
    vec4 atlasTexel = texture(tBaseColor, voxelAtlasUv(vUv, vTextureTile));
    bool isFoliageTile = (vTextureTile == 7u || vTextureTile == 13u || vTextureTile == 14u);
    // Leaf cutouts are shared with the depth and shadow passes, so foliage
    // holes admit sky light and do not leave opaque cube-shaped shadows.
    if (isFoliageTile && atlasTexel.a < 0.5)
        discard;
    vec4 baseTexel = vec4(atlasTexel.rgb * vColor.rgb, atlasTexel.a * vColor.a);
    float alpha = uMaterial.baseColorFactor.a * baseTexel.a;
    if (uMaterial.surfaceParams.w > 0.5 && uMaterial.surfaceParams.w < 1.5 && alpha < uMaterial.surfaceParams.x) discard;
    vec3 albedo = uMaterial.baseColorFactor.rgb * baseTexel.rgb;
    // Face orientation is handled by the geometric normal in the lighting
    // equations. Do not bake face darkening into albedo: it contaminates both
    // direct and indirect energy and doubles up with ambient occlusion.

    vec3 nTex = texture(tNormal, vUv).xyz * 2.0 - 1.0;
    nTex.xy *= uMaterial.normalParams.x;
    vec3 Nw = normalize(TBN * nTex);

    vec3 mr = texture(tMetalRough, vUv).rgb;
    float roughTex = mr.g;
    float metalTex = mr.b;

    float metallic = clamp(uMaterial.metallicRoughnessFactor.x * metalTex, 0.0, 1.0);
    float roughness = clamp(uMaterial.metallicRoughnessFactor.y * roughTex, 0.04, 1.0);

    vec3 V = normalize(uCamera.camPos - vPosW);
    vec3 L = normalize(uLight.lightDir);
    vec3 H = normalize(V + L);

    float NoL = max(dot(Nw, L), 0.0);
    float NoV = max(dot(Nw, V), 0.0);
    float VoH = max(dot(V, H), 0.0);

    vec3 radiance = uLight.lightColor * uLight.lightIntensity;

    
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 F  = FresnelSchlick(VoH, F0);
    float D = DistributionGGX(Nw, H, roughness);
    float G = GeometrySmith(Nw, V, L, roughness);

    vec3 numerator = D * G * F;
    float denom = max(4.0 * NoV * NoL, 1e-6);
    vec3 specular = numerator / denom;

    vec3 kS = F;
    vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);

    vec3 diffuse = (kD * albedo) / PI;
    // The geometric normal must drive shadow bias; normal maps only affect
    // lighting and must not move the shadow receiver or cause shadow swim.
    float rawShadow = sampleSunShadow(vPosW, N, L);
    // Direct sunlight is a separate energy term: a fully occluded receiver
    // receives no direct sun. Sky/hemisphere illumination below supplies fill.
    float directVisibility = rawShadow;
    vec3 directLighting = (diffuse + specular) * radiance * NoL * directVisibility;
    vec3 col = directLighting;

    float hemi = clamp(Nw.y * 0.5 + 0.5, 0.0, 1.0);
    // Linear hemispherical irradiance: stronger ground bounce keeps vertical
    // voxel faces readable in shade, while the cool sky term preserves an
    // upward-facing color gradient. Keep synchronized with LightingPolicy.hpp.
    vec3 groundAmbient = vec3(0.52, 0.60, 0.70);
    vec3 skyAmbient = vec3(1.10, 1.26, 1.48);
    vec3 skyAmb = mix(groundAmbient, skyAmbient, pow(hemi, 0.90));
    float foliageBacklight = isFoliageTile ? pow(max(dot(-Nw, L), 0.0), 2.0) : 0.0;
    vec3 indirectIrradiance = skyAmb;
    if (isFoliageTile)
        indirectIrradiance = skyAmb * 1.22 + radiance * (0.035 * foliageBacklight);
    float occlusionSample = texture(tOcclusion, vUv).r;
    float materialOcclusion = mix(1.0, occlusionSample,
                                  clamp(uMaterial.occlusionParams.x, 0.0, 1.0));
    // Keep ambient occlusion confined to indirect light. Direct sun remains
    // unaffected, matching the intended glTF PBR separation.
    // GTAO is screen-space and affects indirect illumination only. Direct sun,
    // CSM visibility and emissive contribution remain unchanged.
    float rawScreenAo = 1.0;
    if (uMaterial.surfaceParams.w < 1.5) {
        // GTAO is full resolution. Fetch the exact corresponding pixel instead
        // of relying on normalized-coordinate filtering at a screen-space
        // boundary. This also keeps the AO/depth pixel correspondence explicit.
        ivec2 aoPixel = clamp(ivec2(gl_FragCoord.xy), ivec2(0), textureSize(tGtao, 0) - ivec2(1));
        rawScreenAo = clamp(texelFetch(tGtao, aoPixel, 0).r, 0.0, 1.0);
    }
    // Screen-space AO is deliberately subtle on voxel worlds. It is an
    // indirect-light detail, not another directional shadow map. Blend it
    // toward 1.0 so even a fully occluded raw AO sample can darken ambient
    // illumination by no more than 24%.
    const float kGtaoLightingStrength = 0.24;
    float screenAo = mix(1.0, rawScreenAo, kGtaoLightingStrength);
    float indirectDiffuseVisibility = materialOcclusion * screenAo * clamp(vVoxelAo, 0.839, 1.0);
    // GTAO is a diffuse-occlusion approximation. Only a small roughness-aware
    // fraction is applied to the low-frequency ambient specular fill.
    float indirectSpecularVisibility = mix(1.0, rawScreenAo,
        kGtaoLightingStrength * 0.25 * (1.0 - roughness)) * materialOcclusion;

    // F8 diagnostic views isolate the source of screen-wide brightness bands.
    // They bypass tonemapping and material lighting so the signal is directly
    // readable: cascade IDs are RGBY, raw shadow is grayscale, GTAO is grayscale.
    int debugMode = int(round(uLight.cascadeBlendParams.w));
    if (debugMode == 1) {
        float viewDepth = -(uCamera.view * vec4(vPosW, 1.0)).z;
        int cascade = 0;
        if (viewDepth > uLight.cascadeSplits.x) cascade = 1;
        if (viewDepth > uLight.cascadeSplits.y) cascade = 2;
        if (viewDepth > uLight.cascadeSplits.z) cascade = 3;
        const vec3 cascadeColors[4] = vec3[4](
            vec3(1.0, 0.12, 0.12),
            vec3(0.12, 1.0, 0.12),
            vec3(0.12, 0.35, 1.0),
            vec3(1.0, 0.85, 0.12)
        );
        outColor = vec4(cascadeColors[cascade], 1.0);
        return;
    }
    if (debugMode == 2) {
        outColor = vec4(vec3(rawShadow), 1.0);
        return;
    }
    if (debugMode == 3) {
        // Show raw AO so diagnostics reveal the estimator itself, not the
        // deliberately reduced lighting contribution above.
        outColor = vec4(vec3(rawScreenAo), 1.0);
        return;
    }

    vec3 indirectDiffuse = (albedo / PI) * indirectIrradiance * indirectDiffuseVisibility;
    vec3 indirectSpecular = F0 * 0.022 * indirectSpecularVisibility;
    col += indirectDiffuse + indirectSpecular;
    col += texture(tEmissive, vUv).rgb * uMaterial.emissiveFactor.rgb;

    // Atmospheric fog is applied in linear HDR space before exposure and tone mapping.
    if (uLight.fogParams.z > 0.5) {
        float viewDistance = length(vPosW - uCamera.camPos);
        float fogFactor = smoothstep(uLight.fogParams.x, max(uLight.fogParams.y, uLight.fogParams.x + 0.001), viewDistance);
        col = mix(col, uLight.fogColor.rgb, fogFactor);
    }

    col *= max(uLight.exposure, 0.0001);
    col = acesTonemap(col);
    // An SRGB swapchain performs the transfer automatically. Only UNORM
    // fallback formats need manual linear-to-sRGB encoding here.
    if (uLight.cascadeBlendParams.z > 0.5)
        col = pow(max(col, vec3(0.0)), vec3(1.0 / 2.2));
    outColor = vec4(col, uMaterial.surfaceParams.w > 1.5 ? alpha : 1.0);
}
