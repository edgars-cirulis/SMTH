#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace Engine::Render::Debug {

struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

struct Vertex {
    float x = 0.0f;
    float y = 0.0f;
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

// A deliberately small, dependency-free 5x7 bitmap text and rectangle builder.
// It creates plain colored triangles; the Vulkan backend only uploads and draws
// the resulting vertices. This keeps the diagnostics UI independent of a
// third-party GUI library and safe to use in the CPU-only test configuration.
class Builder {
   public:
    void clear() { vertices.clear(); }

    void reserve(std::size_t count) { vertices.reserve(count); }

    void addRect(float x, float y, float width, float height, Color color)
    {
        if (!(width > 0.0f) || !(height > 0.0f))
            return;

        const Vertex topLeft{ x, y, color.r, color.g, color.b, color.a };
        const Vertex topRight{ x + width, y, color.r, color.g, color.b, color.a };
        const Vertex bottomRight{ x + width, y + height, color.r, color.g, color.b, color.a };
        const Vertex bottomLeft{ x, y + height, color.r, color.g, color.b, color.a };
        vertices.insert(vertices.end(), { topLeft, topRight, bottomRight, topLeft, bottomRight, bottomLeft });
    }

    void addText(float x, float y, std::string_view text, float scale, Color color)
    {
        if (!(scale > 0.0f))
            return;

        float penX = x;
        for (char raw : text) {
            if (raw == '\n') {
                y += 9.0f * scale;
                penX = x;
                continue;
            }

            const char c = (raw >= 'a' && raw <= 'z') ? static_cast<char>(raw - ('a' - 'A')) : raw;
            const std::array<std::uint8_t, 7> rows = glyph(c);
            for (std::size_t row = 0; row < rows.size(); ++row) {
                for (std::size_t column = 0; column < 5; ++column) {
                    const std::uint8_t bit = static_cast<std::uint8_t>(1u << (4u - static_cast<unsigned int>(column)));
                    if ((rows[row] & bit) != 0u)
                        addRect(penX + static_cast<float>(column) * scale, y + static_cast<float>(row) * scale, scale, scale, color);
                }
            }
            penX += 6.0f * scale;
        }
    }

    const std::vector<Vertex>& data() const noexcept { return vertices; }
    std::size_t vertexCount() const noexcept { return vertices.size(); }

   private:
    static constexpr std::array<std::uint8_t, 7> glyph(char c) noexcept
    {
        switch (c) {
            case 'A':
                return { 0b01110, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001 };
            case 'B':
                return { 0b11110, 0b10001, 0b10001, 0b11110, 0b10001, 0b10001, 0b11110 };
            case 'C':
                return { 0b01111, 0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b01111 };
            case 'D':
                return { 0b11110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b11110 };
            case 'E':
                return { 0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b11111 };
            case 'F':
                return { 0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b10000 };
            case 'G':
                return { 0b01111, 0b10000, 0b10000, 0b10111, 0b10001, 0b10001, 0b01111 };
            case 'H':
                return { 0b10001, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001 };
            case 'I':
                return { 0b11111, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b11111 };
            case 'J':
                return { 0b00111, 0b00010, 0b00010, 0b00010, 0b10010, 0b10010, 0b01100 };
            case 'K':
                return { 0b10001, 0b10010, 0b10100, 0b11000, 0b10100, 0b10010, 0b10001 };
            case 'L':
                return { 0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b11111 };
            case 'M':
                return { 0b10001, 0b11011, 0b10101, 0b10101, 0b10001, 0b10001, 0b10001 };
            case 'N':
                return { 0b10001, 0b11001, 0b10101, 0b10011, 0b10001, 0b10001, 0b10001 };
            case 'O':
                return { 0b01110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110 };
            case 'P':
                return { 0b11110, 0b10001, 0b10001, 0b11110, 0b10000, 0b10000, 0b10000 };
            case 'Q':
                return { 0b01110, 0b10001, 0b10001, 0b10001, 0b10101, 0b10010, 0b01101 };
            case 'R':
                return { 0b11110, 0b10001, 0b10001, 0b11110, 0b10100, 0b10010, 0b10001 };
            case 'S':
                return { 0b01111, 0b10000, 0b10000, 0b01110, 0b00001, 0b00001, 0b11110 };
            case 'T':
                return { 0b11111, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100 };
            case 'U':
                return { 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110 };
            case 'V':
                return { 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01010, 0b00100 };
            case 'W':
                return { 0b10001, 0b10001, 0b10001, 0b10101, 0b10101, 0b10101, 0b01010 };
            case 'X':
                return { 0b10001, 0b10001, 0b01010, 0b00100, 0b01010, 0b10001, 0b10001 };
            case 'Y':
                return { 0b10001, 0b10001, 0b01010, 0b00100, 0b00100, 0b00100, 0b00100 };
            case 'Z':
                return { 0b11111, 0b00001, 0b00010, 0b00100, 0b01000, 0b10000, 0b11111 };
            case '0':
                return { 0b01110, 0b10001, 0b10011, 0b10101, 0b11001, 0b10001, 0b01110 };
            case '1':
                return { 0b00100, 0b01100, 0b00100, 0b00100, 0b00100, 0b00100, 0b01110 };
            case '2':
                return { 0b01110, 0b10001, 0b00001, 0b00010, 0b00100, 0b01000, 0b11111 };
            case '3':
                return { 0b11110, 0b00001, 0b00001, 0b01110, 0b00001, 0b00001, 0b11110 };
            case '4':
                return { 0b00010, 0b00110, 0b01010, 0b10010, 0b11111, 0b00010, 0b00010 };
            case '5':
                return { 0b11111, 0b10000, 0b10000, 0b11110, 0b00001, 0b00001, 0b11110 };
            case '6':
                return { 0b01110, 0b10000, 0b10000, 0b11110, 0b10001, 0b10001, 0b01110 };
            case '7':
                return { 0b11111, 0b00001, 0b00010, 0b00100, 0b01000, 0b01000, 0b01000 };
            case '8':
                return { 0b01110, 0b10001, 0b10001, 0b01110, 0b10001, 0b10001, 0b01110 };
            case '9':
                return { 0b01110, 0b10001, 0b10001, 0b01111, 0b00001, 0b00001, 0b01110 };
            case ':':
                return { 0b00000, 0b00100, 0b00100, 0b00000, 0b00100, 0b00100, 0b00000 };
            case '.':
                return { 0b00000, 0b00000, 0b00000, 0b00000, 0b00000, 0b01100, 0b01100 };
            case ',':
                return { 0b00000, 0b00000, 0b00000, 0b00000, 0b00100, 0b00100, 0b01000 };
            case '-':
                return { 0b00000, 0b00000, 0b00000, 0b11111, 0b00000, 0b00000, 0b00000 };
            case '+':
                return { 0b00000, 0b00100, 0b00100, 0b11111, 0b00100, 0b00100, 0b00000 };
            case '/':
                return { 0b00001, 0b00010, 0b00010, 0b00100, 0b01000, 0b01000, 0b10000 };
            case '%':
                return { 0b11001, 0b11010, 0b00100, 0b01000, 0b10110, 0b00110, 0b00000 };
            case '#':
                return { 0b01010, 0b11111, 0b01010, 0b01010, 0b11111, 0b01010, 0b00000 };
            case '[':
                return { 0b01110, 0b01000, 0b01000, 0b01000, 0b01000, 0b01000, 0b01110 };
            case ']':
                return { 0b01110, 0b00010, 0b00010, 0b00010, 0b00010, 0b00010, 0b01110 };
            case '(':
                return { 0b00010, 0b00100, 0b01000, 0b01000, 0b01000, 0b00100, 0b00010 };
            case ')':
                return { 0b01000, 0b00100, 0b00010, 0b00010, 0b00010, 0b00100, 0b01000 };
            case '=':
                return { 0b00000, 0b11111, 0b00000, 0b11111, 0b00000, 0b00000, 0b00000 };
            case '_':
                return { 0b00000, 0b00000, 0b00000, 0b00000, 0b00000, 0b00000, 0b11111 };
            case '?':
                return { 0b01110, 0b10001, 0b00001, 0b00010, 0b00100, 0b00000, 0b00100 };
            case '!':
                return { 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00000, 0b00100 };
            case '|':
                return { 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100 };
            case ' ':
                return { 0, 0, 0, 0, 0, 0, 0 };
            default:
                return { 0b11111, 0b10001, 0b00110, 0b00100, 0b00110, 0b10001, 0b11111 };
        }
    }

    std::vector<Vertex> vertices;
};

}  // namespace Engine::Render::Debug
