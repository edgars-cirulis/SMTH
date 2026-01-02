#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace Engine::Gfx {
struct RgbaImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> pixels;
};

RgbaImage loadTga(const std::filesystem::path& path);
}
