// Unpacks the vertex layout written by Engine::Voxel::packVertex
// (src/engine/voxel/PackedVertex.hpp). Keep the two in sync.
#ifndef VOXEL_VERTEX_GLSL
#define VOXEL_VERTEX_GLSL

struct VoxelVertex {
    vec3 position;   // Chunk-local, on whole block corners.
    vec3 normal;     // Along one axis.
    vec2 uv;         // In blocks, so that a tile repeats across a merged quad.
    uint tile;
    float occlusion; // 1 is fully open.
    vec2 light;      // Sky and block light, 0 to 1.
};

VoxelVertex unpackVoxelVertex(uvec2 bits) {
    VoxelVertex v;
    v.position = vec3(float(bits.x & 31u), float((bits.x >> 5) & 31u), float((bits.x >> 10) & 31u));
    uint axis = (bits.x >> 15) & 3u;
    v.normal = vec3(0.0);
    v.normal[axis] = ((bits.x >> 17) & 1u) != 0u ? -1.0 : 1.0;
    v.tile = (bits.x >> 18) & 63u;
    // Tiles repeat every block, so any whole-number offset gives the same picture:
    // X faces run along z and y, Y faces along z and x, Z faces along x and y.
    v.uv = axis == 0u ? v.position.zy : (axis == 1u ? v.position.zx : v.position.xy);
    v.light = vec2(float(bits.y & 255u), float((bits.y >> 8) & 255u)) / 255.0;
    v.occlusion = float((bits.y >> 16) & 255u) / 255.0;
    return v;
}

#endif
