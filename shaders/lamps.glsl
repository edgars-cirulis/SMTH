#ifndef LAMPS_GLSL
#define LAMPS_GLSL

struct LampLight {
    vec3 diffuse;
    vec3 specular;
};

const float LAMP_REACH = 13.0;

LampLight lampLight(vec3 position, vec3 normal, vec3 toCamera, float spread, float roughness, vec3 F0, bool foliage) {
    LampLight light;
    light.diffuse = vec3(0.0);
    light.specular = vec3(0.0);
    int count = int(uFrame.lampInfo.x);
    if (count == 0 || (spread < 0.05 && uFrame.lampInfo.y < 0.5))
        return light;
    float alpha = max(roughness * roughness, 0.02);
    for (int i = 0; i < count; ++i) {
        vec3 toLamp = uFrame.lampSpots[i].xyz - position;
        float squared = dot(toLamp, toLamp);
        if (squared > LAMP_REACH * LAMP_REACH)
            continue;
        float distance = sqrt(squared);
        vec3 direction = toLamp / max(distance, 1e-3);
        vec3 walk = abs(toLamp);
        float expected = uFrame.lampSpots[i].w - (walk.x + walk.y + walk.z) / 15.0;
        float seen = smoothstep(-0.23, -0.08, spread - expected);
        float edge = squared / (LAMP_REACH * LAMP_REACH);
        float window = (1.0 - edge * edge) * (1.0 - edge * edge);
        float facing = dot(normal, direction);
        float reaching = foliage ? 0.45 + 0.35 * abs(facing) : max(facing, 0.0);
        vec3 arriving = uFrame.lampGlow[i].rgb * (seen * window * reaching / (1.35 - uFrame.lampGlow[i].w + uFrame.lampGlow[i].w * squared));
        light.diffuse += arriving;
        if (reaching > 0.0 && !foliage) {
            vec3 halfway = normalize(direction + toCamera);
            float nearness = max(dot(normal, halfway), 0.0);
            float wide = clamp(alpha + 0.06 / max(distance, 0.3), 0.0, 1.0);
            float wide2 = wide * wide;
            float peak = nearness * nearness * (wide2 - 1.0) + 1.0;
            float lobe = wide2 / max(3.14159265 * peak * peak, 1e-5) * (alpha * alpha / wide2);
            vec3 fresnel = F0 + (1.0 - F0) * pow(1.0 - max(dot(direction, halfway), 0.0), 5.0);
            light.specular += min(lobe, 40.0) * 0.25 * fresnel * arriving;
        }
    }
    return light;
}

const float FLAME_WIDTH = 0.075;
const float FLAME_LIFT = 0.15;
const float FLAME_BRIGHTNESS = 7.0;

vec3 mirroredLamps(vec3 position, vec3 direction, float roughness, float unblocked) {
    vec3 sum = vec3(0.0);
    int count = int(uFrame.lampInfo.x);
    for (int i = 0; i < count; ++i) {
        vec3 toFlame = uFrame.lampSpots[i].xyz + vec3(0.0, FLAME_LIFT, 0.0) - position;
        float along = dot(toFlame, direction);
        if (along <= 0.05 || along > unblocked + 0.5)
            continue;
        vec3 aside = (toFlame - direction * along) * vec3(1.0, 0.45, 1.0);
        float width = FLAME_WIDTH + along * roughness * roughness;
        float narrowing = FLAME_WIDTH / width;
        sum += uFrame.lampGlow[i].rgb * (exp(-dot(aside, aside) / (width * width)) * narrowing * narrowing);
    }
    return sum * FLAME_BRIGHTNESS;
}

#endif
