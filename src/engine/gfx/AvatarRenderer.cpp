#include "AvatarRenderer.hpp"

#include <algorithm>

namespace Engine::Gfx {
AvatarRenderer::AvatarRenderer(VulkanContext& context)
{
    for (Buffer& buffer : buffers)
        buffer = Buffer(context.deviceRef(), sizeof(Render::AvatarInstance) * Render::kAvatarPartCount, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
}

void AvatarRenderer::upload(std::uint32_t slot, std::span<const Render::AvatarInstance> parts)
{
    const std::size_t count = std::min(parts.size(), Render::kAvatarPartCount);
    buffers[slot].write(parts.data(), count * sizeof(Render::AvatarInstance));
    counts[slot] = static_cast<std::uint32_t>(count);
}

void AvatarRenderer::clear(std::uint32_t slot)
{
    counts[slot] = 0;
}

void AvatarRenderer::draw(VkCommandBuffer cmd, std::uint32_t slot) const
{
    if (counts[slot] == 0)
        return;
    const VkBuffer buffer = buffers[slot].handle();
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &offset);
    vkCmdDraw(cmd, kVerticesPerPart, counts[slot], 0, 0);
}
}
