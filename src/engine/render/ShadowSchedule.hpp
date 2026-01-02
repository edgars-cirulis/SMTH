#pragma once

#include "ShadowCascades.hpp"

#include <array>
#include <cstdint>

namespace Engine::Render {
class ShadowSchedule {
   public:
    static constexpr std::array<std::uint32_t, kShadowCascadeCount> kPeriod{ 1, 1, 2, 4 };
    static constexpr std::array<std::uint32_t, kShadowCascadeCount> kPhase{ 0, 0, 0, 1 };
    static constexpr float kSlackBlocks = 1.0f;
    static constexpr float kLightCosine = 0.99985f;

    struct Plan {
        ShadowCascades cascades;
        std::uint32_t redraw = 0;
    };

    Plan plan(const ShadowCascades& fitted, const glm::vec3& towardsSun, bool staggered);

    void invalidate() noexcept { valid = false; }

   private:
    bool valid = false;
    std::uint64_t frame = 0;
    glm::vec3 light{ 0.0f, 1.0f, 0.0f };
    ShadowCascades kept;
};
}
