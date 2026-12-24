#include "AvatarRenderer.hpp"

#include <algorithm>
#include <cstring>

namespace Engine::Gfx {
AvatarRenderer::AvatarRenderer(VulkanContext& context)
{
    for (Buffer& buffer : buffers)
        buffer = Buffer(context.deviceRef(), sizeof(Render::AvatarInstance) * (Render::kAvatarPartCount + Render::kMaxProps),
                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
}

void AvatarRenderer::upload(std::uint32_t slot, std::span<const Render::AvatarInstance> body, std::span<const Render::AvatarInstance> props)
{
    body = body.first(std::min(body.size(), Render::kAvatarPartCount));
    props = props.first(std::min(props.size(), Render::kMaxProps));
    if (!body.empty())
        buffers[slot].write(body.data(), body.size_bytes());
    if (!props.empty())
        std::memcpy(buffers[slot].mapped() + body.size_bytes(), props.data(), props.size_bytes());
    counts[slot] = { static_cast<std::uint32_t>(body.size()), static_cast<std::uint32_t>(props.size()) };
}

void AvatarRenderer::drawBody(VkCommandBuffer cmd, std::uint32_t slot) const
{
    draw(cmd, slot, 0, counts[slot].body);
}

void AvatarRenderer::drawProps(VkCommandBuffer cmd, std::uint32_t slot) const
{
    draw(cmd, slot, counts[slot].body, counts[slot].props);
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
