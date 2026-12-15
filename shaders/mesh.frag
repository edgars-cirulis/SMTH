#version 450

#include "shared.glsl"

layout(location = 0) in vec3 vNrm;
layout(location = 1) in vec2 vUv;
layout(location = 2) in vec3 vPosW;
layout(location = 3) in vec4 vTangent;
layout(location = 4) in vec4 vColor;
layout(location = 5) flat in uint vTextureTile;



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

float sampleCascadeShadow(vec3 worldPos, vec3 geometricNormal, vec3 L, int cascade) {
    // Shadow receivers use the geometric surface normal, never the normal-map
    // perturbed shading normal. The per-cascade texel footprint keeps the
    // offset proportional to the actual orthographic shadow-map resolution.
    vec3 N = normalize(geometricNormal);
    float noL = clamp(dot(N, normalize(L)), 0.0, 1.0);
    float slope = sqrt(max(1.0 - noL * noL, 0.0)) / max(noL, 0.20);
    float texelWorld = max(uLight.cascadeTexelWorldSizes[cascade], 0.001);
    float normalBiasWorld = clamp(texelWorld * (0.45 + 0.20 * slope), 0.006, 0.05);
    vec3 biasedWorldPos = worldPos + N * normalBiasWorld;

    vec4 clip = uLight.cascadeViewProj[cascade] * vec4(biasedWorldPos, 1.0);
    if (clip.w <= 0.0) return 1.0;
    vec3 proj = clip.xyz / clip.w;
    vec2 uv = proj.xy * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) ||
        proj.z <= 0.0 || proj.z >= 1.0) return 1.0;

    // A very small depth-space offset complements the normal offset. Keep it
    // in world units so cascade depth-range changes do not change its scale.
    float cascadeDepthRange = max(uLight.cascadeDepthRanges[cascade], 1.0);
    float depthBiasWorld = 0.004 + texelWorld * 0.05;
    float bias = depthBiasWorld / cascadeDepthRange;
    // All four cascade layers use the same fixed 2048x2048 resolution.
    vec2 texel = vec2(1.0 / 2048.0);
    float visibility = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 sampleUv = uv + vec2(x, y) * texel;
            float closest = 1.0;
            if (cascade == 0) closest = texture(tShadowMaps[0], sampleUv).r;
            else if (cascade == 1) closest = texture(tShadowMaps[1], sampleUv).r;
            else if (cascade == 2) closest = texture(tShadowMaps[2], sampleUv).r;
            else closest = texture(tShadowMaps[3], sampleUv).r;
            visibility += (proj.z - bias <= closest) ? 1.0 : 0.0;
        }
    }
    return visibility / 9.0;
}

float sampleSunShadow(vec3 worldPos, vec3 N, vec3 L) {
    float viewDepth = -(uCamera.view * vec4(worldPos, 1.0)).z;

    // Outside the final camera split, the directional shadow is not covered.
    if (viewDepth <= 0.0 || viewDepth > uLight.cascadeSplits.w)
        return 1.0;

    int cascade = 0;
    if (viewDepth > uLight.cascadeSplits.x) cascade = 1;
    if (viewDepth > uLight.cascadeSplits.y) cascade = 2;
    if (viewDepth > uLight.cascadeSplits.z) cascade = 3;

    float currentVisibility = sampleCascadeShadow(worldPos, N, L, cascade);

    // Blend over the final 12% of each cascade interval. The next cascade's
    // frustum is expanded backwards by the same amount on the CPU, so both
    // projections validly cover the complete transition region.
    if (cascade < 3 && uLight.cascadeBlendParams.y > 0.001) {
        float intervalStart = (cascade == 0)
            ? uLight.cascadeBlendParams.x
            : uLight.cascadeSplits[cascade - 1];
        float intervalEnd = uLight.cascadeSplits[cascade];
        float intervalLength = max(intervalEnd - intervalStart, 0.001);
        float blendStart = intervalEnd -
            intervalLength * clamp(uLight.cascadeBlendParams.y, 0.01, 0.25);

        if (viewDepth > blendStart) {
            float nextVisibility = sampleCascadeShadow(worldPos, N, L, cascade + 1);
            float blend = smoothstep(blendStart, intervalEnd, viewDepth);
            currentVisibility = mix(currentVisibility, nextVisibility, blend);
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
    vec4 baseTexel = vec4(atlasTexel.rgb * vColor.rgb, atlasTexel.a * vColor.a);
    float alpha = uMaterial.baseColorFactor.a * baseTexel.a;
    if (uMaterial.surfaceParams.w > 0.5 && uMaterial.surfaceParams.w < 1.5 && alpha < uMaterial.surfaceParams.x) discard;
    vec3 albedo = uMaterial.baseColorFactor.rgb * baseTexel.rgb;
    // Deliberate voxel face lighting: top faces remain brightest, vertical
    // faces are slightly shaded, and undersides are darker for clear block form.
    float voxelFaceShade = N.y > 0.5 ? 1.0 : (N.y < -0.5 ? 0.58 : 0.80);
    albedo *= voxelFaceShade;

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
    float shadow = sampleSunShadow(vPosW, N, L);
    vec3 col = (diffuse + specular) * radiance * NoL * shadow;

    float hemi = clamp(Nw.y * 0.5 + 0.5, 0.0, 1.0);
    // A practical indoor-friendly hemispherical ambient term. This is not
    // a replacement for image-based lighting, but prevents unlit interior
    // faces from collapsing to black while an HDR environment is unavailable.
    vec3 groundAmbient = vec3(0.075, 0.082, 0.095);
    vec3 skyAmbient = vec3(0.20, 0.27, 0.37);
    vec3 skyAmb = mix(groundAmbient, skyAmbient, pow(hemi, 1.15));
    float occlusionSample = texture(tOcclusion, vUv).r;
    float occlusion = mix(1.0, occlusionSample, clamp(uMaterial.occlusionParams.x, 0.0, 1.0));
    // Keep ambient occlusion confined to indirect light. Direct sun remains
    // unaffected, matching the intended glTF PBR separation.
    // GTAO is screen-space and affects indirect illumination only. Direct sun,
    // CSM visibility and emissive contribution remain unchanged.
    float screenAo = 1.0;
    if (uMaterial.surfaceParams.w < 1.5) {
        vec2 screenUv = gl_FragCoord.xy / vec2(textureSize(tGtao, 0));
        screenAo = clamp(texture(tGtao, screenUv).r, 0.0, 1.0);
    }
    col += (albedo / PI) * skyAmb * occlusion * screenAo;
    col += F0 * 0.022 * screenAo;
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
