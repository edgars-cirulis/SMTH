#version 450

layout(location = 0) out vec2 vNdc;

// One triangle that covers the screen.
void main() {
    vNdc = vec2(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0);
    gl_Position = vec4(vNdc, 1.0, 1.0);  // At the far plane: the sky fills what no geometry covers.
}
