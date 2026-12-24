#pragma once

#include <array>
#include <string_view>
#include <vector>

namespace Engine::Render {
struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

struct Point {
    float x = 0.0f;
    float y = 0.0f;
};

enum class OverlayKind { Solid, Letters, Panel, Glow, Surface };

struct OverlayVertex {
    float x = 0.0f;
    float y = 0.0f;
    float u = 0.0f;
    float v = 0.0f;
    Color color;
    std::array<float, 4> shape{};
};

class OverlayCanvas {
   public:
    void rect(float x, float y, float width, float height, Color color);
    void quad(const std::array<Point, 4>& corners, Color color);
    void text(float x, float y, std::string_view text, float scale, Color color);

    void clear() noexcept { triangles.clear(); }
    const std::vector<OverlayVertex>& vertices() const noexcept { return triangles; }

   protected:
    std::vector<OverlayVertex> triangles;
};
}
