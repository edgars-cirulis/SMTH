#pragma once

#include "Resources.hpp"
#include "VulkanContext.hpp"
#include "engine/render/ShaderInterface.hpp"

#include <array>
#include <span>

namespace Engine::Gfx {
class AvatarRenderer {
   public:
    static constexpr std::uint32_t kVerticesPerPart = 36;

    explicit AvatarRenderer(VulkanContext& context);

    void upload(std::uint32_t slot, std::span<const Render::AvatarInstance> parts);
    void clear(std::uint32_t slot);
    void draw(VkCommandBuffer cmd, std::uint32_t slot) const;

   private:
    std::array<Buffer, kFramesInFlight> buffers;
    std::array<std::uint32_t, kFramesInFlight> counts{};
};
}
