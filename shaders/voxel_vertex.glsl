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
    float waterDepth; // Blocks of water below the corner (water faces only).
    uint axis;       // Of the normal.
    uvec2 corner;    // 1 on the far side of the quad along the two axes after the normal's, otherwise 0.
};

VoxelVertex unpackVoxelVertex(uvec2 bits) {
    VoxelVertex v;
    // The height has sixteenths of a block more in bits 26 to 29: water stands below the top of its block.
    v.position = vec3(float(bits.x & 31u), float((bits.x >> 5) & 31u) + float((bits.x >> 26) & 15u) * (1.0 / 16.0), float((bits.x >> 10) & 31u));
    uint axis = (bits.x >> 15) & 3u;
    v.normal = vec3(0.0);
    v.normal[axis] = ((bits.x >> 17) & 1u) != 0u ? -1.0 : 1.0;
    v.tile = (bits.x >> 18) & 255u;
    // Tiles repeat every block, so any whole-number offset gives the same picture.
    // u runs along the tangent and v against the bitangent of mesh.vert, so that a tile looks upright
    // and unmirrored from outside, and a normal map made with green up lights correctly. The atlas rows
    // run downwards. X faces run along z and y, Y faces along z and x, Z faces along x and y.
    float facing = v.normal[axis];
    v.uv = axis == 0u ? vec2(-facing * v.position.z, -v.position.y)
                      : (axis == 1u ? vec2(facing * v.position.z, -v.position.x) : vec2(facing * v.position.x, -v.position.y));
    v.light = vec2(float(bits.y & 255u), float((bits.y >> 8) & 255u)) / 255.0;
    v.occlusion = float((bits.y >> 16) & 255u) / 255.0;
    v.waterDepth = float((bits.y >> 24) & 255u);
    v.axis = axis;
    v.corner = uvec2(bits.x >> 30 & 1u, bits.x >> 31);
    return v;
}

// Greedy meshing leaves T-junctions: the edge of a long quad runs past the corners of several short ones,
// and the rasteriser can leave hairline gaps there that show whatever is far behind (white specks in a
// dark cave). Solid quads are grown by a hair along their own plane so that neighbours overlap instead.
// Not for water: it is blended, and the overlap would be drawn twice.
const float QUAD_SEAL = 0.005;

vec3 sealedPosition(VoxelVertex v) {
    vec3 p = v.position;
    uint u = (v.axis + 1u) % 3u;
    uint w = (v.axis + 2u) % 3u;
    p[u] += v.corner.x != 0u ? QUAD_SEAL : -QUAD_SEAL;
    p[w] += v.corner.y != 0u ? QUAD_SEAL : -QUAD_SEAL;
    return p;
}

#endif
