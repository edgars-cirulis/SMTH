#pragma once

#include <array>
#include <string_view>
#include <vector>

// Coloured triangles for the diagnostics overlay: rectangles and a small 5x7
// bitmap font, so no GUI library is needed.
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

// Position in pixels from the top-left corner.
struct OverlayVertex {
    float x = 0.0f;
    float y = 0.0f;
    Color color;
};

class OverlayCanvas {
   public:
    // Ignores empty rectangles.
    void rect(float x, float y, float width, float height, Color color);
    // A filled convex polygon of four corners, given in order around it, in either direction.
    void quad(const std::array<Point, 4>& corners, Color color);
    // Lower case is drawn as upper case. '\n' starts a new line.
    void text(float x, float y, std::string_view text, float scale, Color color);

    const std::vector<OverlayVertex>& vertices() const noexcept { return triangles; }

   private:
    std::vector<OverlayVertex> triangles;
};

}  // namespace Engine::Render
