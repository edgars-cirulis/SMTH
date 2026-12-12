
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct ImageRGBA8 {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> pixels;

    [[nodiscard]] bool valid() const noexcept
    {
        return width > 0 && height > 0 && pixels.size() == static_cast<size_t>(width) * height * 4;
    }
};

// Input path must be UTF-8.
// Output is tightly packed RGBA8, 4 bytes per pixel.
[[nodiscard]]
bool loadImageRGBA8_WIC(const std::string& path, ImageRGBA8& out, std::string& err);
