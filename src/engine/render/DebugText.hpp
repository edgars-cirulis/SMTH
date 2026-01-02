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

struct OverlayVertex {
    float x = 0.0f;
    float y = 0.0f;
    Color color;
};

class OverlayCanvas {
   public:
    void rect(float x, float y, float width, float height, Color color);
    void quad(const std::array<Point, 4>& corners, Color color);
    void text(float x, float y, std::string_view text, float scale, Color color);

    const std::vector<OverlayVertex>& vertices() const noexcept { return triangles; }

   private:
    std::vector<OverlayVertex> triangles;
};
}
