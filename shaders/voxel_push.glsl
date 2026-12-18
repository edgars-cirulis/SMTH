// Mirrors Engine::Render::VoxelPush. Only the shadow vertex shader reads it.
layout(push_constant) uniform VoxelPush {
    mat4 shadowViewProj;  // The cascade being rendered.
} pc;
