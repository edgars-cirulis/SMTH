#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace Engine::Gfx {

struct RgbaImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> pixels;  // Top-down rows.
};

// Reads an uncompressed 32-bit true-colour TGA file.
RgbaImage loadTga(const std::filesystem::path& path);

}  // namespace Engine::Gfx
