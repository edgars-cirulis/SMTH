#include "engine/gfx/RenderGraph.hpp"

#include <iostream>

int main()
{
    using ImageUse = RenderGraph::ImageUse;
    struct Case {
        ImageUse use;
        VkImageLayout expected;
        const char* name;
    };

    const Case cases[] = {
        { ImageUse::ColorAttachment, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, "color attachment" },
        { ImageUse::DepthAttachment, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, "depth attachment" },
        { ImageUse::Sampled, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, "sampled color" },
        { ImageUse::SampledDepth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, "sampled depth" },
        { ImageUse::Storage, VK_IMAGE_LAYOUT_GENERAL, "storage image" },
        { ImageUse::Present, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, "present" },
    };

    for (const Case& c : cases) {
        if (RenderGraph::layoutForImageUse(c.use) != c.expected) {
            std::cerr << "RenderGraph layout mismatch for " << c.name << '\n';
            return 1;
        }
    }

    std::cout << "RenderGraph image-use layouts: PASS\n";
    return 0;
}
