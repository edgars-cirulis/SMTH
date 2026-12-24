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

    struct Groups {
        std::span<const Render::AvatarInstance> body;
        std::span<const Render::AvatarInstance> figures;
        std::span<const Render::AvatarInstance> props;
    };

    void upload(std::uint32_t slot, Groups groups);
    void drawBody(VkCommandBuffer cmd, std::uint32_t slot) const;
    void drawFigures(VkCommandBuffer cmd, std::uint32_t slot) const;
    void drawProps(VkCommandBuffer cmd, std::uint32_t slot) const;

   private:
    struct Counts {
        std::uint32_t body = 0;
        std::uint32_t figures = 0;
        std::uint32_t props = 0;
    };

    void draw(VkCommandBuffer cmd, std::uint32_t slot, std::uint32_t first, std::uint32_t count) const;

    std::array<Buffer, kFramesInFlight> buffers;
    std::array<Counts, kFramesInFlight> counts{};
};
}
