// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/gfx/TgaImage.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

using namespace Engine::Gfx;

namespace {

std::vector<std::uint8_t> makeTga(std::uint16_t width,
                                  std::uint16_t height,
                                  std::uint8_t descriptor,
                                  const std::vector<std::uint8_t>& pixels,
                                  std::uint8_t idLength = 0,
                                  std::uint8_t type = 2,
                                  std::uint8_t depth = 32)
{
    std::vector<std::uint8_t> file(18, 0);
    file[0] = idLength;
    file[2] = type;
    file[12] = static_cast<std::uint8_t>(width & 0xffu);
    file[13] = static_cast<std::uint8_t>(width >> 8u);
    file[14] = static_cast<std::uint8_t>(height & 0xffu);
    file[15] = static_cast<std::uint8_t>(height >> 8u);
    file[16] = depth;
    file[17] = descriptor;
    file.insert(file.end(), idLength, 0xee);
    file.insert(file.end(), pixels.begin(), pixels.end());
    return file;
}

void write(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

bool refuses(const std::filesystem::path& path)
{
    try {
        loadTga(path);
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

}  // namespace

int main()
{
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "csos_tga_image_smoke.tga";

    // 2x2, stored bottom row first, the usual TGA order. File bytes are B, G, R, A.
    const std::vector<std::uint8_t> bottomUp{
        3,  2,  1,  255, 13, 12, 11, 255,  // Bottom row: pixels (1,2,3) and (11,12,13).
        23, 22, 21, 128, 33, 32, 31, 64,   // Top row.
    };
    write(path, makeTga(2, 2, 0x08, bottomUp));
    RgbaImage image = loadTga(path);
    assert(image.width == 2 && image.height == 2 && image.pixels.size() == 16);
    // Rows come out top-down, as R, G, B, A.
    assert((image.pixels[0] == 21 && image.pixels[1] == 22 && image.pixels[2] == 23 && image.pixels[3] == 128));
    assert((image.pixels[4] == 31 && image.pixels[5] == 32 && image.pixels[6] == 33 && image.pixels[7] == 64));
    assert((image.pixels[8] == 1 && image.pixels[9] == 2 && image.pixels[10] == 3 && image.pixels[11] == 255));
    assert((image.pixels[12] == 11 && image.pixels[13] == 12 && image.pixels[14] == 13 && image.pixels[15] == 255));

    // The same picture stored top-down is the same picture.
    const std::vector<std::uint8_t> topDown{ 23, 22, 21, 128, 33, 32, 31, 64, 3, 2, 1, 255, 13, 12, 11, 255 };
    write(path, makeTga(2, 2, 0x08 | 0x20, topDown));
    assert(loadTga(path).pixels == image.pixels);

    // An image id field in front of the pixels is skipped.
    write(path, makeTga(2, 2, 0x08, bottomUp, 5));
    assert(loadTga(path).pixels == image.pixels);

    // Things that are not what the loader reads.
    write(path, makeTga(2, 2, 0x08, bottomUp, 0, 10));  // Run-length encoded.
    assert(refuses(path));
    write(path, makeTga(2, 2, 0x08, bottomUp, 0, 2, 24));  // No alpha.
    assert(refuses(path));
    write(path, makeTga(0, 0, 0x08, {}));
    assert(refuses(path));
    write(path, {});
    assert(refuses(path));
    write(path, std::vector<std::uint8_t>(10, 0));  // Shorter than a header.
    assert(refuses(path));

    // Truncated pixels, and a header that announces far more than the file holds, which must be refused
    // before memory for the announced size is set aside (65535 x 65535 x 4 bytes is 16 GiB).
    write(path, makeTga(2, 2, 0x08, std::vector<std::uint8_t>(bottomUp.begin(), bottomUp.end() - 1)));
    assert(refuses(path));
    write(path, makeTga(65535, 65535, 0x08, bottomUp));
    assert(refuses(path));
    // An id field that runs past the end of the file.
    write(path, makeTga(1, 1, 0x08, {}, 200));
    assert(refuses(path));

    assert(refuses(std::filesystem::temp_directory_path() / "csos_no_such_file.tga"));

    std::filesystem::remove(path);
    std::cout << "TGA image smoke passed\n";
    return 0;
}
