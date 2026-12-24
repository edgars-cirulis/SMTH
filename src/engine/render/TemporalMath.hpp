#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace Engine::Render {
inline constexpr std::uint32_t kJitterPhases = 8;

constexpr float radicalInverse(std::uint32_t index, std::uint32_t base) noexcept
{
    float result = 0.0f;
    float scale = 1.0f / static_cast<float>(base);
    while (index > 0) {
        result += static_cast<float>(index % base) * scale;
        index /= base;
        scale /= static_cast<float>(base);
    }
    return result;
}

constexpr glm::vec2 jitterOffset(std::uint32_t frame) noexcept
{
    const std::uint32_t index = frame % kJitterPhases + 1;
    return { radicalInverse(index, 2) - 0.5f, radicalInverse(index, 3) - 0.5f };
}

inline glm::mat4 jitteredProjection(const glm::mat4& projection, glm::vec2 pixels, std::uint32_t width, std::uint32_t height) noexcept
{
    glm::mat4 result = projection;
    result[2][0] -= 2.0f * pixels.x / static_cast<float>(width);
    result[2][1] -= 2.0f * pixels.y / static_cast<float>(height);
    return result;
}

inline glm::mat4 reprojectionMatrix(const glm::mat4& previousProjection,
                                    const glm::mat4& previousView,
                                    const glm::vec3& originShift,
                                    const glm::mat4& currentView) noexcept
{
    return previousProjection * previousView * glm::translate(glm::mat4(1.0f), originShift) * glm::inverse(currentView);
}
}
