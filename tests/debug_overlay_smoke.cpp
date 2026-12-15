#include "engine/render/DebugOverlay.hpp"

#include <cmath>
#include <cstddef>
#include <iostream>

int main()
{
    Engine::Render::Debug::Builder builder;
    builder.reserve(2048);
    builder.addRect(4.0f, 8.0f, 120.0f, 40.0f, { 0.02f, 0.04f, 0.08f, 0.85f });
    builder.addText(10.0f, 14.0f, "FPS 60.0 / FRAME 16.7 MS", 1.5f, { 1.0f, 1.0f, 1.0f, 1.0f });

    const auto& vertices = builder.data();
    if (vertices.empty() || (vertices.size() % 3u) != 0u) {
        std::cerr << "debug overlay builder did not produce triangle-list geometry\n";
        return 1;
    }

    bool sawTextOutsidePanel = false;
    for (const auto& vertex : vertices) {
        if (!std::isfinite(vertex.x) || !std::isfinite(vertex.y) || !std::isfinite(vertex.r) || !std::isfinite(vertex.g) ||
            !std::isfinite(vertex.b) || !std::isfinite(vertex.a)) {
            std::cerr << "debug overlay generated a non-finite vertex\n";
            return 1;
        }
        if (vertex.x > 124.0f || vertex.y > 48.0f)
            sawTextOutsidePanel = true;
    }
    if (!sawTextOutsidePanel) {
        std::cerr << "debug overlay text geometry was not generated\n";
        return 1;
    }

    builder.clear();
    if (builder.vertexCount() != 0u) {
        std::cerr << "debug overlay clear did not reset the vertex list\n";
        return 1;
    }

    std::cout << "debug overlay builder smoke test passed\n";
    return 0;
}
