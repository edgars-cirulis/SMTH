#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace Engine::Gfx {
enum class MipFilter : std::uint8_t { SrgbColor, LinearData, NormalMap };

struct TextureMipLevel {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> pixels;
};

struct TextureMipOptions {
    MipFilter filter = MipFilter::LinearData;
    std::uint32_t maxLevels = 5;
    bool preserveAlphaCoverage = false;
    std::uint32_t tileColumns = 0;
    std::uint32_t tileRows = 0;
    std::uint32_t tileCellSize = 0;
    std::uint32_t tileGutter = 0;
    std::uint32_t tileContentSize = 0;
    std::vector<std::uint32_t> alphaCoverageTiles;
};

std::vector<TextureMipLevel> buildTextureMipChain(std::uint32_t width,
                                                  std::uint32_t height,
                                                  std::span<const std::uint8_t> rgba,
                                                  const TextureMipOptions& options);
}
