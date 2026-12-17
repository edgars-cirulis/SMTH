// Cascaded sun shadows with percentage-closer filtering. Needs shared.glsl.
#ifndef SHADOW_SAMPLING_GLSL
#define SHADOW_SAMPLING_GLSL

int cascadeForDepth(float viewDepth) {
    int cascade = 0;
    if (viewDepth > uFrame.cascadeSplits.x) cascade = 1;
    if (viewDepth > uFrame.cascadeSplits.y) cascade = 2;
    if (viewDepth > uFrame.cascadeSplits.z) cascade = 3;
    return cascade;
}

float compareShadowTexel(int cascade, ivec2 texel, ivec2 mapSize, float referenceDepth) {
    // Taps outside the map count as lit.
    if (any(lessThan(texel, ivec2(0))) || any(greaterThanEqual(texel, mapSize)))
        return 1.0;
    return referenceDepth <= texelFetch(tShadowMaps, ivec3(texel, cascade), 0).r ? 1.0 : 0.0;
}

// Interpolates four depth comparisons rather than four depths.
float sampleBilinearShadow(int cascade, vec2 uv, float referenceDepth) {
    ivec2 mapSize = textureSize(tShadowMaps, 0).xy;
    vec2 texelPosition = uv * vec2(mapSize) - 0.5;
    ivec2 base = ivec2(floor(texelPosition));
    vec2 fraction = fract(texelPosition);

    float c00 = compareShadowTexel(cascade, base, mapSize, referenceDepth);
    float c10 = compareShadowTexel(cascade, base + ivec2(1, 0), mapSize, referenceDepth);
    float c01 = compareShadowTexel(cascade, base + ivec2(0, 1), mapSize, referenceDepth);
    float c11 = compareShadowTexel(cascade, base + ivec2(1, 1), mapSize, referenceDepth);
    return mix(mix(c00, c10, fraction.x), mix(c01, c11, fraction.x), fraction.y);
}

// valid is false if this cascade cannot cover the whole filter footprint.
float sampleCascade(vec3 position, vec3 normal, vec3 toSun, int cascade, out bool valid) {
    float noL = clamp(dot(normal, toSun), 0.0, 1.0);
    float slope = sqrt(max(1.0 - noL * noL, 0.0)) / max(noL, 0.20);
    // The normal offset complements the caster-side rasterizer depth bias.
    float normalBias = clamp(0.008 + 0.004 * slope, 0.008, 0.022);

    vec4 clip = uFrame.cascadeViewProj[cascade] * vec4(position + normal * normalBias, 1.0);
    if (clip.w <= 0.0) {
        valid = false;
        return 1.0;
    }
    vec3 projected = clip.xyz / clip.w;
    vec2 uv = projected.xy * 0.5 + 0.5;
    vec2 texelSize = 1.0 / vec2(textureSize(tShadowMaps, 0).xy);

    const float guardTexels = 1.75;
    vec2 margin = guardTexels * texelSize;
    valid = projected.z > 0.0 && projected.z < 1.0 && all(greaterThanEqual(uv, margin)) &&
            all(lessThanEqual(uv, vec2(1.0) - margin));
    if (!valid)
        return 1.0;

    const float depthBiasBlocks = 0.004;
    float referenceDepth = projected.z - depthBiasBlocks / max(uFrame.shadowDepthRange, 1.0);

    // A 3x3 tent of bilinear comparisons, about 2.5 texels wide, which keeps
    // the silhouette of thin foliage.
    const float offsets[3] = float[3](-0.75, 0.0, 0.75);
    const float weights[3] = float[3](1.0, 2.0, 1.0);
    float visibility = 0.0;
    float weightSum = 0.0;
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 3; ++x) {
            float weight = weights[x] * weights[y];
            vec2 offset = vec2(offsets[x], offsets[y]) * texelSize;
            visibility += weight * sampleBilinearShadow(cascade, uv + offset, referenceDepth);
            weightSum += weight;
        }
    }
    return visibility / weightSum;
}

// 0 is fully shadowed, 1 fully lit. normal is the geometric one.
float sampleSunShadow(vec3 position, vec3 normal, vec3 toSun) {
    float viewDepth = -(uFrame.view * vec4(position, 1.0)).z;
    if (viewDepth <= 0.0 || viewDepth > uFrame.cascadeSplits.w)
        return 1.0;

    int cascade = cascadeForDepth(viewDepth);
    bool valid = false;
    float visibility = sampleCascade(position, normal, toSun, cascade, valid);

    // Near a map edge, fall back to a neighbouring cascade that does cover it.
    if (!valid) {
        if (cascade < 3) {
            float next = sampleCascade(position, normal, toSun, cascade + 1, valid);
            if (valid)
                return next;
        }
        if (cascade > 0) {
            float previous = sampleCascade(position, normal, toSun, cascade - 1, valid);
            if (valid)
                return previous;
        }
        return 1.0;
    }

    // Cross-fade into the next cascade, but only where it is valid too.
    if (cascade < 3 && uFrame.cascadeBlendFraction > 0.001) {
        float start = cascade == 0 ? uFrame.cameraNear : uFrame.cascadeSplits[cascade - 1];
        float end = uFrame.cascadeSplits[cascade];
        float blendStart = end - max(end - start, 0.001) * clamp(uFrame.cascadeBlendFraction, 0.01, 0.35);
        if (viewDepth > blendStart) {
            float next = sampleCascade(position, normal, toSun, cascade + 1, valid);
            if (valid)
                visibility = mix(visibility, next, smoothstep(blendStart, end, viewDepth));
        }
    }
    return visibility;
}

#endif
