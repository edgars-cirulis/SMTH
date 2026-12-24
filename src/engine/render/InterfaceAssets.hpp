#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Engine::Render {
enum class Face : std::uint8_t { Text, Title };

struct Glyph {
    float advance = 0.0f;
    std::int16_t left = 0;
    std::int16_t top = 0;
    std::uint16_t width = 0;
    std::uint16_t height = 0;
    std::uint16_t atlasX = 0;
    std::uint16_t atlasY = 0;
};

class Font {
   public:
    static constexpr std::size_t kFaces = 2;

    static Font load(const std::filesystem::path& path);

    const Glyph& glyph(Face face, char32_t code) const;
    bool has(char32_t code) const { return faces[0].glyphs.contains(code); }
    float width(Face face, std::string_view text, float size) const;
    float capHeight(Face face, float size) const { return faces[static_cast<std::size_t>(face)].capHeight * size / emSize; }
    float em() const noexcept { return emSize; }
    float spread() const noexcept { return spreadPixels; }
    std::uint32_t atlasWidth() const noexcept { return sheetWidth; }
    std::uint32_t atlasHeight() const noexcept { return sheetHeight; }
    const std::vector<std::byte>& atlas() const noexcept { return sheet; }

   private:
    struct FaceData {
        float ascent = 0.0f;
        float descent = 0.0f;
        float capHeight = 0.0f;
        std::unordered_map<char32_t, Glyph> glyphs;
    };

    std::array<FaceData, kFaces> faces;
    std::vector<std::byte> sheet;
    std::uint32_t sheetWidth = 0;
    std::uint32_t sheetHeight = 0;
    float emSize = 1.0f;
    float spreadPixels = 1.0f;
};

char32_t nextCharacter(std::string_view text, std::size_t& at) noexcept;
void appendCharacter(std::string& text, char32_t code);
}
