#ifndef SHADOW_SAMPLING_GLSL
#define SHADOW_SAMPLING_GLSL

int cascadeForDepth(float viewDepth) {
    int cascade = 0;
    if (viewDepth > uFrame.cascadeSplits.x) cascade = 1;
    if (viewDepth > uFrame.cascadeSplits.y) cascade = 2;
    if (viewDepth > uFrame.cascadeSplits.z) cascade = 3;
    return cascade;
}

float sampleShadowTap(int cascade, vec2 uv, float referenceDepth) {
    return texture(tShadowMaps, vec4(uv, float(cascade), referenceDepth));
}

const float PENUMBRA_BLOCKS = 0.07;
const float PENUMBRA_MAX_TEXELS = 5.0;

float interleavedGradientNoise(vec2 pixel) {
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

float cascadeTexelBlocks(int cascade) {
    mat4 m = uFrame.cascadeViewProj[cascade];
    float perUnitUv = 2.0 / length(vec3(m[0][0], m[1][0], m[2][0]));
    return perUnitUv / float(textureSize(tShadowMaps, 0).x);
}

float sampleCascade(vec3 position, vec3 normal, vec3 toSun, int cascade, out bool valid) {
    float noL = clamp(dot(normal, toSun), 0.0, 1.0);
    float slope = sqrt(max(1.0 - noL * noL, 0.0)) / max(noL, 0.20);
    float normalBias = clamp(0.008 + 0.004 * slope, 0.008, 0.022);

    mat4 m = uFrame.cascadeViewProj[cascade];
    vec4 clip = m * vec4(position + normal * normalBias, 1.0);
    if (clip.w <= 0.0) {
        valid = false;
        return 1.0;
    }
    vec3 projected = clip.xyz / clip.w;
    vec2 uv = projected.xy * 0.5 + 0.5;
    vec2 texelSize = 1.0 / vec2(textureSize(tShadowMaps, 0).xy);

    float texelBlocks = cascadeTexelBlocks(cascade);
    float radius = clamp(PENUMBRA_BLOCKS / texelBlocks, 1.0, PENUMBRA_MAX_TEXELS);

    float guardTexels = radius + 1.0;
    vec2 margin = guardTexels * texelSize;
    valid = projected.z > 0.0 && projected.z < 1.0 && all(greaterThanEqual(uv, margin)) &&
            all(lessThanEqual(uv, vec2(1.0) - margin));
    if (!valid)
        return 1.0;

    const float depthBiasBlocks = 0.004;
    float referenceDepth = projected.z - depthBiasBlocks / max(uFrame.shadowDepthRange, 1.0);

    vec3 axisX = normalize(vec3(m[0][0], m[1][0], m[2][0]));
    vec3 axisY = normalize(vec3(m[0][1], m[1][1], m[2][1]));
    vec3 rowZ = vec3(m[0][2], m[1][2], m[2][2]);
    float depthPerBlock = length(rowZ);
    float alongLight = dot(normal, rowZ / depthPerBlock);
    alongLight = abs(alongLight) < 0.12 ? (alongLight < 0.0 ? -0.12 : 0.12) : alongLight;
    vec2 planeSlope = -depthPerBlock * vec2(dot(normal, axisX), dot(normal, axisY)) / alongLight;

    int taps = int(clamp(ceil(radius * 3.0), 5.0, 16.0));
    float turn = 6.2831853 * interleavedGradientNoise(gl_FragCoord.xy);
    float visibility = 0.0;
    for (int i = 0; i < taps; ++i) {
        float angle = float(i) * 2.39996323 + turn;
        vec2 offsetTexels = sqrt((float(i) + 0.5) / float(taps)) * radius * vec2(cos(angle), sin(angle));
        float planeDepth = dot(planeSlope, offsetTexels) * texelBlocks;
        visibility += sampleShadowTap(cascade, uv + offsetTexels * texelSize, referenceDepth + planeDepth);
    }
    return visibility / float(taps);
}

float sampleSunShadow(vec3 position, vec3 normal, vec3 toSun) {
    float viewDepth = -(uFrame.view * vec4(position, 1.0)).z;
    if (viewDepth <= 0.0 || viewDepth > uFrame.cascadeSplits.w)
        return 1.0;

    int cascade = cascadeForDepth(viewDepth);
    bool valid = false;
    float visibility = sampleCascade(position, normal, toSun, cascade, valid);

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
