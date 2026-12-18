#include "DebugText.hpp"

#include <algorithm>
#include <array>
#include <cstdint>

namespace Engine::Render {

namespace {

constexpr int kGlyphColumns = 5;
constexpr float kGlyphAdvance = 6.0f;
constexpr float kLineAdvance = 9.0f;

// Seven rows from the top; the highest of the five bits is the left column.
using GlyphRows = std::array<std::uint8_t, 7>;

struct Glyph {
    char character;
    GlyphRows rows;
};

// clang-format off
constexpr std::array kFont{
    Glyph{ 'A', { 0b01110, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001 } },
    Glyph{ 'B', { 0b11110, 0b10001, 0b10001, 0b11110, 0b10001, 0b10001, 0b11110 } },
    Glyph{ 'C', { 0b01111, 0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b01111 } },
    Glyph{ 'D', { 0b11110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b11110 } },
    Glyph{ 'E', { 0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b11111 } },
    Glyph{ 'F', { 0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b10000 } },
    Glyph{ 'G', { 0b01111, 0b10000, 0b10000, 0b10111, 0b10001, 0b10001, 0b01111 } },
    Glyph{ 'H', { 0b10001, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001 } },
    Glyph{ 'I', { 0b11111, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b11111 } },
    Glyph{ 'J', { 0b00111, 0b00010, 0b00010, 0b00010, 0b10010, 0b10010, 0b01100 } },
    Glyph{ 'K', { 0b10001, 0b10010, 0b10100, 0b11000, 0b10100, 0b10010, 0b10001 } },
    Glyph{ 'L', { 0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b11111 } },
    Glyph{ 'M', { 0b10001, 0b11011, 0b10101, 0b10101, 0b10001, 0b10001, 0b10001 } },
    Glyph{ 'N', { 0b10001, 0b11001, 0b10101, 0b10011, 0b10001, 0b10001, 0b10001 } },
    Glyph{ 'O', { 0b01110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110 } },
    Glyph{ 'P', { 0b11110, 0b10001, 0b10001, 0b11110, 0b10000, 0b10000, 0b10000 } },
    Glyph{ 'Q', { 0b01110, 0b10001, 0b10001, 0b10001, 0b10101, 0b10010, 0b01101 } },
    Glyph{ 'R', { 0b11110, 0b10001, 0b10001, 0b11110, 0b10100, 0b10010, 0b10001 } },
    Glyph{ 'S', { 0b01111, 0b10000, 0b10000, 0b01110, 0b00001, 0b00001, 0b11110 } },
    Glyph{ 'T', { 0b11111, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100 } },
    Glyph{ 'U', { 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110 } },
    Glyph{ 'V', { 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01010, 0b00100 } },
    Glyph{ 'W', { 0b10001, 0b10001, 0b10001, 0b10101, 0b10101, 0b10101, 0b01010 } },
    Glyph{ 'X', { 0b10001, 0b10001, 0b01010, 0b00100, 0b01010, 0b10001, 0b10001 } },
    Glyph{ 'Y', { 0b10001, 0b10001, 0b01010, 0b00100, 0b00100, 0b00100, 0b00100 } },
    Glyph{ 'Z', { 0b11111, 0b00001, 0b00010, 0b00100, 0b01000, 0b10000, 0b11111 } },
    Glyph{ '0', { 0b01110, 0b10001, 0b10011, 0b10101, 0b11001, 0b10001, 0b01110 } },
    Glyph{ '1', { 0b00100, 0b01100, 0b00100, 0b00100, 0b00100, 0b00100, 0b01110 } },
    Glyph{ '2', { 0b01110, 0b10001, 0b00001, 0b00010, 0b00100, 0b01000, 0b11111 } },
    Glyph{ '3', { 0b11110, 0b00001, 0b00001, 0b01110, 0b00001, 0b00001, 0b11110 } },
    Glyph{ '4', { 0b00010, 0b00110, 0b01010, 0b10010, 0b11111, 0b00010, 0b00010 } },
    Glyph{ '5', { 0b11111, 0b10000, 0b10000, 0b11110, 0b00001, 0b00001, 0b11110 } },
    Glyph{ '6', { 0b01110, 0b10000, 0b10000, 0b11110, 0b10001, 0b10001, 0b01110 } },
    Glyph{ '7', { 0b11111, 0b00001, 0b00010, 0b00100, 0b01000, 0b01000, 0b01000 } },
    Glyph{ '8', { 0b01110, 0b10001, 0b10001, 0b01110, 0b10001, 0b10001, 0b01110 } },
    Glyph{ '9', { 0b01110, 0b10001, 0b10001, 0b01111, 0b00001, 0b00001, 0b01110 } },
    Glyph{ ':', { 0b00000, 0b00100, 0b00100, 0b00000, 0b00100, 0b00100, 0b00000 } },
    Glyph{ '.', { 0b00000, 0b00000, 0b00000, 0b00000, 0b00000, 0b01100, 0b01100 } },
    Glyph{ ',', { 0b00000, 0b00000, 0b00000, 0b00000, 0b00100, 0b00100, 0b01000 } },
    Glyph{ '-', { 0b00000, 0b00000, 0b00000, 0b11111, 0b00000, 0b00000, 0b00000 } },
    Glyph{ '+', { 0b00000, 0b00100, 0b00100, 0b11111, 0b00100, 0b00100, 0b00000 } },
    Glyph{ '/', { 0b00001, 0b00010, 0b00010, 0b00100, 0b01000, 0b01000, 0b10000 } },
    Glyph{ '%', { 0b11001, 0b11010, 0b00100, 0b01000, 0b10110, 0b00110, 0b00000 } },
    Glyph{ '#', { 0b01010, 0b11111, 0b01010, 0b01010, 0b11111, 0b01010, 0b00000 } },
    Glyph{ '[', { 0b01110, 0b01000, 0b01000, 0b01000, 0b01000, 0b01000, 0b01110 } },
    Glyph{ ']', { 0b01110, 0b00010, 0b00010, 0b00010, 0b00010, 0b00010, 0b01110 } },
    Glyph{ '(', { 0b00010, 0b00100, 0b01000, 0b01000, 0b01000, 0b00100, 0b00010 } },
    Glyph{ ')', { 0b01000, 0b00100, 0b00010, 0b00010, 0b00010, 0b00100, 0b01000 } },
    Glyph{ '=', { 0b00000, 0b11111, 0b00000, 0b11111, 0b00000, 0b00000, 0b00000 } },
    Glyph{ '_', { 0b00000, 0b00000, 0b00000, 0b00000, 0b00000, 0b00000, 0b11111 } },
    Glyph{ '?', { 0b01110, 0b10001, 0b00001, 0b00010, 0b00100, 0b00000, 0b00100 } },
    Glyph{ '!', { 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00000, 0b00100 } },
    Glyph{ '|', { 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100 } },
};
// clang-format on

constexpr GlyphRows kUnknownGlyph{ 0b11111, 0b10001, 0b00110, 0b00100, 0b00110, 0b10001, 0b11111 };

const GlyphRows& glyphFor(char character)
{
    const auto found = std::ranges::find(kFont, character, &Glyph::character);
    return found != kFont.end() ? found->rows : kUnknownGlyph;
}

}  // namespace

void OverlayCanvas::rect(float x, float y, float width, float height, Color color)
{
    if (width <= 0.0f || height <= 0.0f)
        return;

    const OverlayVertex topLeft{ x, y, color };
    const OverlayVertex topRight{ x + width, y, color };
    const OverlayVertex bottomRight{ x + width, y + height, color };
    const OverlayVertex bottomLeft{ x, y + height, color };
    triangles.insert(triangles.end(), { topLeft, topRight, bottomRight, topLeft, bottomRight, bottomLeft });
}

void OverlayCanvas::quad(const std::array<Point, 4>& corners, Color color)
{
    const auto vertex = [&](std::size_t i) { return OverlayVertex{ corners[i].x, corners[i].y, color }; };
    triangles.insert(triangles.end(), { vertex(0), vertex(1), vertex(2), vertex(0), vertex(2), vertex(3) });
}

void OverlayCanvas::text(float x, float y, std::string_view text, float scale, Color color)
{
    float penX = x;
    for (char character : text) {
        if (character == '\n') {
            y += kLineAdvance * scale;
            penX = x;
            continue;
        }
        if (character >= 'a' && character <= 'z')
            character = static_cast<char>(character - 'a' + 'A');

        if (character != ' ') {
            const GlyphRows& rows = glyphFor(character);
            for (std::size_t row = 0; row < rows.size(); ++row) {
                for (int column = 0; column < kGlyphColumns; ++column) {
                    if (rows[row] & (1u << (kGlyphColumns - 1 - column)))
                        rect(penX + float(column) * scale, y + float(row) * scale, scale, scale, color);
                }
            }
        }
        penX += kGlyphAdvance * scale;
    }
}

}  // namespace Engine::Render
