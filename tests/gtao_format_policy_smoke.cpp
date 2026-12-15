#include "engine/gfx/VulkanImageFormatPolicy.hpp"

#include <iostream>

int main()
{
    using VulkanImageFormatPolicy::chooseGtaoStorageFormat;

    if (chooseGtaoStorageFormat(true, true, true) != VK_FORMAT_R16_SFLOAT) {
        std::cerr << "GTAO should prefer R16_SFLOAT when extended storage formats are enabled\n";
        return 1;
    }
    if (chooseGtaoStorageFormat(false, true, true) != VK_FORMAT_R32_SFLOAT) {
        std::cerr << "GTAO must use the R32_SFLOAT core fallback when extended formats are disabled\n";
        return 1;
    }
    if (chooseGtaoStorageFormat(true, false, true) != VK_FORMAT_R32_SFLOAT) {
        std::cerr << "GTAO must fall back when R16_SFLOAT lacks combined storage/sampled support\n";
        return 1;
    }
    if (chooseGtaoStorageFormat(false, false, false) != VK_FORMAT_UNDEFINED) {
        std::cerr << "GTAO must report unsupported when neither AO format is supported\n";
        return 1;
    }

    std::cout << "GTAO image-format fallback policy: PASS\n";
    return 0;
}
