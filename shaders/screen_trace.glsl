#ifndef SCREEN_TRACE_GLSL
#define SCREEN_TRACE_GLSL

#include "camera_ray.glsl"

const float TRACE_SKY_DEPTH = 0.99999;
const int TRACE_REFINES = 5;

bool onScreen(vec2 uv) {
    return all(greaterThanEqual(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0)));
}

float gapBehindSurface(sampler2D depthMap, vec3 q, vec2 uv) {
    float depth = textureLod(depthMap, uv, 0.0).r;
    return depth >= TRACE_SKY_DEPTH ? -1.0 : -viewDistance(depth) - q.z;
}

float traceScreen(sampler2D depthMap, vec3 origin, vec3 direction, float noise, int steps, float maxDistance, out vec2 hitUv,
                  out float hitDistance) {
    hitUv = vec2(0.0);
    hitDistance = 1e4;
    float towardsCamera = 1.0 - smoothstep(0.1, 0.5, direction.z);
    if (towardsCamera <= 0.0)
        return 0.0;
    float stepLength = max(0.14, 0.010 * -origin.z) * (40.0 / float(steps));
    float growth = 1.0 + 4.0 / float(steps);
    float travelled = stepLength * (0.35 + 0.65 * noise);
    float previous = 0.0;
    for (int i = 0; i < steps; ++i) {
        vec3 q = origin + direction * travelled;
        if (q.z > -0.12 || travelled > maxDistance)
            break;
        vec2 uv = projectToScreen(q);
        if (!onScreen(uv))
            break;
        float gap = gapBehindSurface(depthMap, q, uv);
        if (gap > 0.0 && gap < (travelled - previous) * 1.6 + 0.12) {
            float low = previous;
            float high = travelled;
            for (int k = 0; k < TRACE_REFINES; ++k) {
                float middle = 0.5 * (low + high);
                vec3 between = origin + direction * middle;
                vec2 at = projectToScreen(between);
                if (onScreen(at) && gapBehindSurface(depthMap, between, at) > 0.0)
                    high = middle;
                else
                    low = middle;
            }
            hitUv = projectToScreen(origin + direction * high);
            hitDistance = high;
            float edge = min(min(hitUv.x, 1.0 - hitUv.x), min(hitUv.y, 1.0 - hitUv.y));
            float reach = 1.0 - smoothstep(0.55 * maxDistance, maxDistance, high);
            return smoothstep(0.0, 0.08, edge) * reach * towardsCamera;
        }
        previous = travelled;
        travelled += stepLength;
        stepLength *= growth;
    }
    return 0.0;
}

#endif
