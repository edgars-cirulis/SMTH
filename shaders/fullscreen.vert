#version 450

layout(location = 0) out vec2 vUv;

// One triangle that covers the screen; uv runs 0..1 over the visible part.
void main() {
    vec2 ndc = vec2(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0);
    vUv = ndc * 0.5 + 0.5;
    gl_Position = vec4(ndc, 0.0, 1.0);
}
