#include "TgaImage.hpp"

#include <array>
#include <fstream>
#include <stdexcept>
#include <string>

namespace Engine::Gfx {

RgbaImage loadTga(const std::filesystem::path& path)
{
    const auto fail = [&](const char* reason) -> std::runtime_error {
        return std::runtime_error(std::string(reason) + ": " + path.string());
    };

    std::ifstream input(path, std::ios::binary);
    if (!input)
        throw fail("Unable to open texture (run the game from its output directory)");

    std::array<std::uint8_t, 18> header{};
    input.read(reinterpret_cast<char*>(header.data()), header.size());
    const bool noColorMap = header[1] == 0;
    const bool uncompressedTrueColor = header[2] == 2;
    const bool bgraWithAlpha = header[16] == 32 && (header[17] & 0x0f) == 8;
    if (!input || !noColorMap || !uncompressedTrueColor || !bgraWithAlpha)
        throw fail("Unsupported TGA format (need uncompressed 32-bit)");

    RgbaImage image;
    image.width = static_cast<std::uint32_t>(header[12]) | (static_cast<std::uint32_t>(header[13]) << 8u);
    image.height = static_cast<std::uint32_t>(header[14]) | (static_cast<std::uint32_t>(header[15]) << 8u);
    const std::size_t pixelBytes = std::size_t{ image.width } * image.height * 4;
    if (pixelBytes == 0)
        throw fail("Empty texture");

    // The header is not trusted: the file has to hold all the pixels it announces before memory is set aside for them.
    const std::streamoff idLength = header[0];
    const std::streamoff pixelsStart = static_cast<std::streamoff>(header.size()) + idLength;
    input.seekg(0, std::ios::end);
    const std::streamoff fileSize = input.tellg();
    if (!input || fileSize < pixelsStart || static_cast<std::uintmax_t>(fileSize - pixelsStart) < pixelBytes)
        throw fail("Truncated texture");
    input.seekg(pixelsStart);

    image.pixels.resize(pixelBytes);
    std::vector<std::uint8_t> bgra(pixelBytes);
    input.read(reinterpret_cast<char*>(bgra.data()), static_cast<std::streamsize>(bgra.size()));
    if (!input)
        throw fail("Truncated texture");

    const bool topOrigin = (header[17] & 0x20u) != 0;
    const bool rightOrigin = (header[17] & 0x10u) != 0;
    for (std::uint32_t y = 0; y < image.height; ++y) {
        const std::uint32_t sourceY = topOrigin ? y : image.height - 1 - y;
        for (std::uint32_t x = 0; x < image.width; ++x) {
            const std::uint32_t sourceX = rightOrigin ? image.width - 1 - x : x;
            const std::uint8_t* source = &bgra[(std::size_t{ sourceY } * image.width + sourceX) * 4];
            std::uint8_t* target = &image.pixels[(std::size_t{ y } * image.width + x) * 4];
            target[0] = source[2];
            target[1] = source[1];
            target[2] = source[0];
            target[3] = source[3];
        }
    }
    return image;
}

}  // namespace Engine::Gfx
