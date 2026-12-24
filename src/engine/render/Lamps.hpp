#pragma once

#include "ShaderInterface.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <span>
#include <vector>

namespace Engine::Render {
struct Lamp {
    glm::vec3 position{ 0.0f };
    bool burning = true;
    bool carried = false;
    glm::vec3 carriedFlame{ 0.0f };
    float carriedScale = 1.0f;
};

struct FlameInstance {
    glm::vec4 spot{ 0.0f };
    glm::vec4 look{ 0.0f };
};
static_assert(sizeof(FlameInstance) == 32);

inline constexpr std::size_t kMaxFlames = 96;
inline constexpr std::uint32_t kFlameVertexCount = 7 * 6;
inline constexpr float kLampLevel = 14.0f / 15.0f;
inline constexpr float kLampRange = 32.0f;
inline constexpr float kFlameRange = 72.0f;

float lampFlicker(float seed, float timeSeconds) noexcept;

class LampSelection {
   public:
    void clear() noexcept { nearest.clear(); }
    void add(const Lamp& lamp, const glm::vec3& eye);
    void finish(float timeSeconds);

    std::uint32_t lampCount() const noexcept { return lamps; }
    bool carried() const noexcept { return carriedLamp; }
    const std::array<glm::vec4, kMaxLamps>& spots() const noexcept { return lampSpots; }
    const std::array<glm::vec4, kMaxLamps>& glow() const noexcept { return lampGlow; }
    std::span<const FlameInstance> flames() const noexcept { return flameInstances; }

   private:
    struct Candidate {
        Lamp lamp;
        float distance = 0.0f;
        float seed = 0.0f;
    };

    std::vector<Candidate> nearest;
    std::vector<FlameInstance> flameInstances;
    std::array<glm::vec4, kMaxLamps> lampSpots{};
    std::array<glm::vec4, kMaxLamps> lampGlow{};
    std::uint32_t lamps = 0;
    bool carriedLamp = false;
};
}
