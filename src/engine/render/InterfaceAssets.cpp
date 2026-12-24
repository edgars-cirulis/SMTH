#include "InterfaceAssets.hpp"

#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace Engine::Render {
namespace {
class Reader {
   public:
    explicit Reader(const std::filesystem::path& path) : name(path.string())
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
            throw std::runtime_error("The game file " + name + " is missing");
        data.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }

    void expect(std::string_view magic)
    {
        if (data.size() < magic.size() || std::string_view(data.data(), magic.size()) != magic)
            throw std::runtime_error("The game file " + name + " is damaged");
        at = magic.size();
    }

    template <typename Value>
    Value take()
    {
        Value value{};
        std::memcpy(&value, need(sizeof(Value)), sizeof(Value));
        return value;
    }

    std::vector<std::byte> bytes(std::size_t count)
    {
        const char* first = need(count);
        std::vector<std::byte> out(count);
        std::memcpy(out.data(), first, count);
        return out;
    }

   private:
    const char* need(std::size_t count)
    {
        if (data.size() - at < count)
            throw std::runtime_error("The game file " + name + " is damaged");
        const char* first = data.data() + at;
        at += count;
        return first;
    }

    std::string name;
    std::string data;
    std::size_t at = 0;
};

constexpr std::uint32_t kLargestSide = 8192;
}

Font Font::load(const std::filesystem::path& path)
{
    Reader file(path);
    file.expect("ARKFONT1");
    Font font;
    font.sheetWidth = file.take<std::uint32_t>();
    font.sheetHeight = file.take<std::uint32_t>();
    const auto faceCount = file.take<std::uint32_t>();
    const auto glyphCount = file.take<std::uint32_t>();
    font.emSize = file.take<float>();
    font.spreadPixels = file.take<float>();
    if (faceCount != kFaces || font.sheetWidth > kLargestSide || font.sheetHeight > kLargestSide)
        throw std::runtime_error("The game file " + path.string() + " is damaged");
    for (FaceData& face : font.faces) {
        face.ascent = file.take<float>();
        face.descent = file.take<float>();
        face.capHeight = file.take<float>();
    }
    for (std::uint32_t i = 0; i < glyphCount; ++i) {
        const auto face = file.take<std::uint32_t>();
        const auto code = file.take<std::uint32_t>();
        Glyph glyph;
        glyph.advance = file.take<float>();
        glyph.left = file.take<std::int16_t>();
        glyph.top = file.take<std::int16_t>();
        glyph.width = file.take<std::uint16_t>();
        glyph.height = file.take<std::uint16_t>();
        glyph.atlasX = file.take<std::uint16_t>();
        glyph.atlasY = file.take<std::uint16_t>();
        font.faces.at(face).glyphs.emplace(static_cast<char32_t>(code), glyph);
    }
    font.sheet = file.bytes(std::size_t{ font.sheetWidth } * font.sheetHeight);
    return font;
}

const Glyph& Font::glyph(Face face, char32_t code) const
{
    static const Glyph blank{};
    const auto& glyphs = faces[static_cast<std::size_t>(face)].glyphs;
    if (const auto found = glyphs.find(code); found != glyphs.end())
        return found->second;
    const auto missing = glyphs.find(U'?');
    return missing == glyphs.end() ? blank : missing->second;
}

float Font::width(Face face, std::string_view text, float size) const
{
    float total = 0.0f;
    for (std::size_t at = 0; at < text.size();)
        total += glyph(face, nextCharacter(text, at)).advance;
    return total * size / emSize;
}

char32_t nextCharacter(std::string_view text, std::size_t& at) noexcept
{
    const auto byte = [&](std::size_t index) { return static_cast<unsigned char>(text[index]); };
    const unsigned char first = byte(at++);
    if (first < 0x80)
        return first;
    const int extra = first >= 0xF0 ? 3 : (first >= 0xE0 ? 2 : (first >= 0xC0 ? 1 : 0));
    if (extra == 0)
        return U'?';
    char32_t code = first & (0x3Fu >> extra);
    for (int i = 0; i < extra; ++i) {
        if (at >= text.size() || (byte(at) & 0xC0u) != 0x80u)
            return U'?';
        code = (code << 6) | (byte(at++) & 0x3Fu);
    }
    return code;
}

void appendCharacter(std::string& text, char32_t code)
{
    const auto push = [&](char32_t value) { text.push_back(static_cast<char>(value)); };
    if (code < 0x80) {
        push(code);
    } else if (code < 0x800) {
        push(0xC0 | (code >> 6));
        push(0x80 | (code & 0x3F));
    } else if (code < 0x10000) {
        push(0xE0 | (code >> 12));
        push(0x80 | ((code >> 6) & 0x3F));
        push(0x80 | (code & 0x3F));
    } else {
        push(0xF0 | (code >> 18));
        push(0x80 | ((code >> 12) & 0x3F));
        push(0x80 | ((code >> 6) & 0x3F));
        push(0x80 | (code & 0x3F));
    }
}
}
