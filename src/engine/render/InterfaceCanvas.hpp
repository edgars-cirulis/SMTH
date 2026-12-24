#pragma once

#include "DebugText.hpp"
#include "InterfaceAssets.hpp"

#include <string>
#include <string_view>

namespace Engine::Render {
struct Area {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    float right() const noexcept { return x + width; }
    float bottom() const noexcept { return y + height; }
    float centerX() const noexcept { return x + 0.5f * width; }
    float centerY() const noexcept { return y + 0.5f * height; }
    bool contains(float pointX, float pointY) const noexcept
    {
        return pointX >= x && pointX < x + width && pointY >= y && pointY < y + height;
    }
    Area inset(float amount) const noexcept { return { x + amount, y + amount, width - 2.0f * amount, height - 2.0f * amount }; }
};

struct Lettering {
    Face face = Face::Text;
    float size = 16.0f;
    Color color;
    float shadow = 0.0f;
};

class InterfaceCanvas : public OverlayCanvas {
   public:
    explicit InterfaceCanvas(const Font& font) : font(font) {}

    float letters(float x, float baseline, std::string_view text, const Lettering& style);
    void symbol(const Area& area, std::string_view character, Color color, float from = 0.0f, float to = 1.0f);
    float centered(float centerX, float baseline, std::string_view text, const Lettering& style);
    float rightAligned(float right, float baseline, std::string_view text, const Lettering& style);
    float widthOf(std::string_view text, const Lettering& style) const { return font.width(style.face, text, style.size); }
    float middleBaseline(const Area& area, const Lettering& style) const;
    std::vector<std::string> wrap(std::string_view text, const Lettering& style, float width) const;
    std::string fitted(std::string_view text, const Lettering& style, float width) const;

    void panel(const Area& area, float radius, Color color);
    void frame(const Area& area, float radius, float thickness, Color color);
    void glow(const Area& area, float softness, Color color);
    void gradient(const Area& area, Color top, Color bottom);
    void sideways(const Area& area, Color left, Color right);
    void surface(const std::array<Point, 4>& corners,
                 const std::array<Point, 4>& coordinates,
                 std::uint32_t layer,
                 Color color,
                 std::uint32_t tint = 0);

    const Font& fontInUse() const noexcept { return font; }

   private:
    void add(const std::array<OverlayVertex, 4>& corners);

    const Font& font;
};

Color colorOf(std::uint32_t srgb, float alpha = 1.0f) noexcept;
Color faded(Color color, float alpha) noexcept;
}
