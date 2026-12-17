#pragma once

#include <vulkan/vulkan.h>

#include <stdexcept>
#include <string>

namespace Engine::Gfx {

// Throws, naming the failed call, unless the result is VK_SUCCESS.
inline void vkCheck(VkResult result, const char* what)
{
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(what) + " failed with VkResult " + std::to_string(static_cast<int>(result)));
}

}  // namespace Engine::Gfx
