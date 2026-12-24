#version 460

layout(push_constant) uniform OutlinePush {
    mat4 viewProj;
    vec4 block;
    vec4 camera;
    vec2 viewport;
    vec2 unused;
    vec4 size;
} pc;

const float kOutside = 0.0015;
const float kTowardCamera = 0.004;
const float kTowardCameraPerBlock = 0.0006;

layout(location = 0) noperspective out float vAcross;
layout(location = 1) flat out float vHalfWidth;

const int kEnd[6] = int[](0, 0, 1, 0, 1, 1);
const float kSide[6] = float[](-1.0, 1.0, 1.0, -1.0, 1.0, -1.0);

vec3 nearerToCamera(vec3 position) {
    vec3 toCamera = pc.camera.xyz - position;
    float distance = length(toCamera);
    float shift = min(kTowardCamera + kTowardCameraPerBlock * distance, 0.5 * distance);
    return position + toCamera / max(distance, 1e-6) * shift;
}

void main() {
    int edge = gl_VertexIndex / 6;
    int corner = gl_VertexIndex % 6;

    int along = edge / 4;
    int first = (along + 1) % 3;
    int second = (along + 2) % 3;
    vec3 start = vec3(0.0);
    start[first] = float(edge & 1);
    start[second] = float((edge >> 1) & 1);
    vec3 finish = start;
    start[along] = 0.0;
    finish[along] = 1.0;
    start = start * (pc.size.xyz + 2.0 * kOutside) - kOutside;
    finish = finish * (pc.size.xyz + 2.0 * kOutside) - kOutside;

    vec4 clipStart = pc.viewProj * vec4(nearerToCamera(pc.block.xyz + start), 1.0);
    vec4 clipFinish = pc.viewProj * vec4(nearerToCamera(pc.block.xyz + finish), 1.0);

    if (clipStart.z < 0.0 && clipFinish.z < 0.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        vAcross = 0.0;
        vHalfWidth = 0.0;
        return;
    }
    if (clipStart.z < 0.0)
        clipStart = mix(clipStart, clipFinish, clipStart.z / (clipStart.z - clipFinish.z));
    else if (clipFinish.z < 0.0)
        clipFinish = mix(clipFinish, clipStart, clipFinish.z / (clipFinish.z - clipStart.z));

    vec3 ndcStart = clipStart.xyz / clipStart.w;
    vec3 ndcFinish = clipFinish.xyz / clipFinish.w;
    vec2 halfScreen = 0.5 * pc.viewport;
    vec2 pixelStart = ndcStart.xy * halfScreen;
    vec2 pixelFinish = ndcFinish.xy * halfScreen;

    vec2 along2d = pixelFinish - pixelStart;
    float length2d = length(along2d);
    along2d = length2d > 1e-4 ? along2d / length2d : vec2(1.0, 0.0);
    vec2 across = vec2(-along2d.y, along2d.x);

    float halfWidth = pc.camera.w + 0.75;
    bool atFinish = kEnd[corner] == 1;
    vec2 pixel = (atFinish ? pixelFinish + along2d * halfWidth : pixelStart - along2d * halfWidth) + across * (kSide[corner] * halfWidth);
    vAcross = kSide[corner] * halfWidth;
    vHalfWidth = pc.camera.w;
    gl_Position = vec4(pixel / halfScreen, atFinish ? ndcFinish.z : ndcStart.z, 1.0);
}
