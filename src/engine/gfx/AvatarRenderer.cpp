#include "AvatarRenderer.hpp"

#include <algorithm>
#include <cstring>

namespace Engine::Gfx {
AvatarRenderer::AvatarRenderer(VulkanContext& context)
{
    for (Buffer& buffer : buffers)
        buffer = Buffer(context.deviceRef(),
                        sizeof(Render::AvatarInstance) * (Render::kAvatarPartCount + Render::kMaxFigures + Render::kMaxProps),
                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
}

void AvatarRenderer::upload(std::uint32_t slot, Groups groups)
{
    groups.body = groups.body.first(std::min(groups.body.size(), Render::kAvatarPartCount));
    groups.figures = groups.figures.first(std::min(groups.figures.size(), Render::kMaxFigures));
    groups.props = groups.props.first(std::min(groups.props.size(), Render::kMaxProps));
    std::byte* target = buffers[slot].mapped();
    for (const std::span<const Render::AvatarInstance> group : { groups.body, groups.figures, groups.props }) {
        if (!group.empty())
            std::memcpy(target, group.data(), group.size_bytes());
        target += group.size_bytes();
    }
    counts[slot] = { static_cast<std::uint32_t>(groups.body.size()), static_cast<std::uint32_t>(groups.figures.size()),
                     static_cast<std::uint32_t>(groups.props.size()) };
}

void AvatarRenderer::drawBody(VkCommandBuffer cmd, std::uint32_t slot) const
{
    draw(cmd, slot, 0, counts[slot].body);
}

void AvatarRenderer::drawFigures(VkCommandBuffer cmd, std::uint32_t slot) const
{
    draw(cmd, slot, counts[slot].body, counts[slot].figures);
}

void AvatarRenderer::drawProps(VkCommandBuffer cmd, std::uint32_t slot) const
{
    draw(cmd, slot, counts[slot].body + counts[slot].figures, counts[slot].props);
}

void AvatarRenderer::draw(VkCommandBuffer cmd, std::uint32_t slot, std::uint32_t first, std::uint32_t count) const
{
    if (count == 0)
        return;
    const VkBuffer buffer = buffers[slot].handle();
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &offset);
    vkCmdDraw(cmd, kVerticesPerPart, count, 0, first);
}
}
