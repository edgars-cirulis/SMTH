#include "InterfaceCanvas.hpp"

#include <algorithm>
#include <cmath>

namespace Engine::Render {
namespace {
constexpr float kindOf(OverlayKind kind)
{
    return static_cast<float>(static_cast<int>(kind));
}

constexpr float kEdge = 1.0f;
}

Color colorOf(std::uint32_t srgb, float alpha) noexcept
{
    const auto channel = [&](int shift) {
        const float value = static_cast<float>((srgb >> shift) & 255u) / 255.0f;
        return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
    };
    return { channel(16), channel(8), channel(0), alpha };
}

Color faded(Color color, float alpha) noexcept
{
    color.a *= alpha;
    return color;
}

void InterfaceCanvas::add(const std::array<OverlayVertex, 4>& corners)
{
    triangles.insert(triangles.end(), { corners[0], corners[1], corners[2], corners[0], corners[2], corners[3] });
}

float InterfaceCanvas::letters(float x, float baseline, std::string_view text, const Lettering& style)
{
    const float scale = style.size / font.em();
    if (style.shadow > 0.0f) {
        const float offset = std::max(1.0f, std::round(style.size * 0.07f));
        letters(x + offset, baseline + offset, text,
                { .face = style.face, .size = style.size, .color = { 0.0f, 0.0f, 0.0f, style.shadow * style.color.a } });
    }
    const std::array<float, 4> shape{ kindOf(OverlayKind::Letters), scale * font.spread(), 0.0f, 0.0f };
    const float sheetX = 1.0f / static_cast<float>(font.atlasWidth());
    const float sheetY = 1.0f / static_cast<float>(font.atlasHeight());
    float pen = x;
    for (std::size_t at = 0; at < text.size();) {
        const Glyph& glyph = font.glyph(style.face, nextCharacter(text, at));
        if (glyph.width > 0) {
            const float left = pen + static_cast<float>(glyph.left) * scale;
            const float top = baseline + static_cast<float>(glyph.top) * scale;
            const float right = left + static_cast<float>(glyph.width) * scale;
            const float bottom = top + static_cast<float>(glyph.height) * scale;
            const float u0 = static_cast<float>(glyph.atlasX) * sheetX;
            const float v0 = static_cast<float>(glyph.atlasY) * sheetY;
            const float u1 = static_cast<float>(glyph.atlasX + glyph.width) * sheetX;
            const float v1 = static_cast<float>(glyph.atlasY + glyph.height) * sheetY;
            add({ OverlayVertex{ left, top, u0, v0, style.color, shape },
                  { right, top, u1, v0, style.color, shape },
                  { right, bottom, u1, v1, style.color, shape },
                  { left, bottom, u0, v1, style.color, shape } });
        }
        pen += glyph.advance * scale;
    }
    return pen;
}

void InterfaceCanvas::symbol(const Area& area, std::string_view character, Color color, float from, float to)
{
    std::size_t at = 0;
    const Glyph& glyph = font.glyph(Face::Text, nextCharacter(character, at));
    if (glyph.width == 0 || to <= from)
        return;
    const float scale = area.height / font.em();
    const float spread = -static_cast<float>(glyph.left);
    const float room = static_cast<float>(glyph.width) - 2.0f * spread;
    const float first = from <= 0.0f ? 0.0f : spread + from * room;
    const float last = to >= 1.0f ? static_cast<float>(glyph.width) : spread + to * room;
    const float sheetX = 1.0f / static_cast<float>(font.atlasWidth());
    const float sheetY = 1.0f / static_cast<float>(font.atlasHeight());
    const std::array<float, 4> shape{ kindOf(OverlayKind::Letters), scale * font.spread() };
    const float left = area.x + (first - spread) * scale;
    const float right = area.x + (last - spread) * scale;
    const float top = area.y - spread * scale;
    const float bottom = top + static_cast<float>(glyph.height) * scale;
    const float u0 = (static_cast<float>(glyph.atlasX) + first) * sheetX;
    const float u1 = (static_cast<float>(glyph.atlasX) + last) * sheetX;
    const float v0 = static_cast<float>(glyph.atlasY) * sheetY;
    const float v1 = static_cast<float>(glyph.atlasY + glyph.height) * sheetY;
    add({ OverlayVertex{ left, top, u0, v0, color, shape },
          { right, top, u1, v0, color, shape },
          { right, bottom, u1, v1, color, shape },
          { left, bottom, u0, v1, color, shape } });
}

float InterfaceCanvas::centered(float centerX, float baseline, std::string_view text, const Lettering& style)
{
    return letters(std::round(centerX - 0.5f * widthOf(text, style)), baseline, text, style);
}

float InterfaceCanvas::rightAligned(float right, float baseline, std::string_view text, const Lettering& style)
{
    return letters(std::round(right - widthOf(text, style)), baseline, text, style);
}

float InterfaceCanvas::middleBaseline(const Area& area, const Lettering& style) const
{
    return std::round(area.centerY() + 0.5f * font.capHeight(style.face, style.size));
}

std::vector<std::string> InterfaceCanvas::wrap(std::string_view text, const Lettering& style, float width) const
{
    std::vector<std::string> lines;
    std::string line;
    const auto finish = [&] {
        lines.push_back(line);
        line.clear();
    };
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = std::min({ text.find(' ', start), text.find('\n', start), text.size() });
        const std::string_view word = text.substr(start, end - start);
        const std::string candidate = line.empty() ? std::string(word) : line + " " + std::string(word);
        if (!line.empty() && widthOf(candidate, style) > width) {
            finish();
            line = word;
        } else {
            line = candidate;
        }
        while (widthOf(line, style) > width) {
            std::size_t cut = line.size() - 1;
            while (cut > 1 && ((static_cast<unsigned char>(line[cut]) & 0xC0u) == 0x80u || widthOf(line.substr(0, cut), style) > width))
                --cut;
            if (cut <= 1)
                break;
            lines.push_back(line.substr(0, cut));
            line.erase(0, cut);
        }
        if (end < text.size() && text[end] == '\n')
            finish();
        start = end + 1;
    }
    if (!line.empty() || lines.empty())
        finish();
    return lines;
}

std::string InterfaceCanvas::fitted(std::string_view text, const Lettering& style, float width) const
{
    if (widthOf(text, style) <= width)
        return std::string(text);
    std::string out(text);
    while (!out.empty() && widthOf(out + "…", style) > width) {
        while (out.size() > 1 && (static_cast<unsigned char>(out.back()) & 0xC0u) == 0x80u)
            out.pop_back();
        out.pop_back();
    }
    return out + "…";
}

void InterfaceCanvas::panel(const Area& area, float radius, Color color)
{
    if (area.width <= 0.0f || area.height <= 0.0f)
        return;
    const float halfX = 0.5f * area.width;
    const float halfY = 0.5f * area.height;
    const float x = area.centerX();
    const float y = area.centerY();
    const float outX = halfX + kEdge;
    const float outY = halfY + kEdge;
    const std::array<float, 4> shape{ kindOf(OverlayKind::Panel), halfX, halfY, std::min({ radius, halfX, halfY }) };
    add({ OverlayVertex{ x - outX, y - outY, -outX, -outY, color, shape },
          { x + outX, y - outY, outX, -outY, color, shape },
          { x + outX, y + outY, outX, outY, color, shape },
          { x - outX, y + outY, -outX, outY, color, shape } });
}

void InterfaceCanvas::frame(const Area& area, float radius, float thickness, Color color)
{
    const float halfX = 0.5f * area.width;
    const float halfY = 0.5f * area.height;
    const float corner = std::min({ radius, halfX, halfY });
    const auto strip = [&](float left, float top, float right, float bottom) {
        const std::array<float, 4> shape{ kindOf(OverlayKind::Panel) + 0.001f * std::min(thickness, 200.0f), halfX, halfY, corner };
        const float x = area.centerX();
        const float y = area.centerY();
        add({ OverlayVertex{ x + left, y + top, left, top, color, shape },
              { x + right, y + top, right, top, color, shape },
              { x + right, y + bottom, right, bottom, color, shape },
              { x + left, y + bottom, left, bottom, color, shape } });
    };
    const float outX = halfX + kEdge;
    const float outY = halfY + kEdge;
    const float band = std::max(corner, thickness) + kEdge;
    strip(-outX, -outY, outX, -halfY + band);
    strip(-outX, halfY - band, outX, outY);
    strip(-outX, -halfY + band, -halfX + band, halfY - band);
    strip(halfX - band, -halfY + band, outX, halfY - band);
}

void InterfaceCanvas::glow(const Area& area, float softness, Color color)
{
    const float halfX = 0.5f * area.width;
    const float halfY = 0.5f * area.height;
    const float x = area.centerX();
    const float y = area.centerY();
    const float outX = halfX + softness;
    const float outY = halfY + softness;
    const std::array<float, 4> shape{ kindOf(OverlayKind::Glow), halfX, halfY, softness };
    add({ OverlayVertex{ x - outX, y - outY, -outX, -outY, color, shape },
          { x + outX, y - outY, outX, -outY, color, shape },
          { x + outX, y + outY, outX, outY, color, shape },
          { x - outX, y + outY, -outX, outY, color, shape } });
}

void InterfaceCanvas::gradient(const Area& area, Color top, Color bottom)
{
    add({ OverlayVertex{ .x = area.x, .y = area.y, .color = top },
          { .x = area.right(), .y = area.y, .color = top },
          { .x = area.right(), .y = area.bottom(), .color = bottom },
          { .x = area.x, .y = area.bottom(), .color = bottom } });
}

void InterfaceCanvas::sideways(const Area& area, Color left, Color right)
{
    add({ OverlayVertex{ .x = area.x, .y = area.y, .color = left },
          { .x = area.right(), .y = area.y, .color = right },
          { .x = area.right(), .y = area.bottom(), .color = right },
          { .x = area.x, .y = area.bottom(), .color = left } });
}

void InterfaceCanvas::surface(const std::array<Point, 4>& corners,
                              const std::array<Point, 4>& coordinates,
                              std::uint32_t layer,
                              Color color,
                              std::uint32_t tint)
{
    const std::array<float, 4> shape{ kindOf(OverlayKind::Surface), static_cast<float>(layer), static_cast<float>(tint & 0xffffffu),
                                      static_cast<float>(tint >> 24) / 255.0f };
    std::array<OverlayVertex, 4> out;
    for (std::size_t i = 0; i < 4; ++i)
        out[i] = { corners[i].x, corners[i].y, coordinates[i].x, coordinates[i].y, color, shape };
    add(out);
}
}
