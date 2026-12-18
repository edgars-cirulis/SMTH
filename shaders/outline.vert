#version 460

// The twelve edges of one block as thin boxes, built from the vertex index.
layout(push_constant) uniform OutlinePush {
    mat4 viewProj;
    vec4 block;  // Lowest corner, relative to the render origin.
} pc;

const float kHalfWidth = 0.007;

// Two triangles per face of a box; bit 0, 1 and 2 of a corner pick x, y and z.
const int kCorners[36] = int[](
    0, 2, 6, 0, 6, 4,  1, 5, 7, 1, 7, 3,
    0, 4, 5, 0, 5, 1,  2, 3, 7, 2, 7, 6,
    0, 1, 3, 0, 3, 2,  4, 6, 7, 4, 7, 5);

void main()
{
    int edge = gl_VertexIndex / 36;
    int corner = kCorners[gl_VertexIndex % 36];
    vec3 pick = vec3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1);

    // Four edges run along each axis, one at each combination of the other two.
    int along = edge / 4;
    int first = (along + 1) % 3;
    int second = (along + 2) % 3;

    vec3 position;
    position[along] = mix(-kHalfWidth, 1.0 + kHalfWidth, pick[along]);
    position[first] = float(edge & 1) + mix(-kHalfWidth, kHalfWidth, pick[first]);
    position[second] = float((edge >> 1) & 1) + mix(-kHalfWidth, kHalfWidth, pick[second]);
    gl_Position = pc.viewProj * vec4(pc.block.xyz + position, 1.0);
}
