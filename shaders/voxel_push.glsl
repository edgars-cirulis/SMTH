// Mirrors Engine::Render::VoxelPush. Used by the mesh and shadow vertex shaders.
layout(push_constant) uniform VoxelPush {
    mat4 shadowViewProj;
    vec4 chunkOffset;  // Relative to the render origin.
} pc;
