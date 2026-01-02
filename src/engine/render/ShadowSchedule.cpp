#include "ShadowSchedule.hpp"

#include <cmath>

namespace Engine::Render {
namespace {
bool covers(const glm::mat4& kept, const glm::mat4& fitted, float slack)
{
    const glm::mat4 backToWorld = glm::inverse(fitted);
    const float unitsPerBlockX = glm::length(glm::vec3(kept[0][0], kept[1][0], kept[2][0]));
    const float unitsPerBlockY = glm::length(glm::vec3(kept[0][1], kept[1][1], kept[2][1]));
    const float limitX = 1.0f + slack * unitsPerBlockX;
    const float limitY = 1.0f + slack * unitsPerBlockY;
    for (const float x : { -1.0f, 1.0f })
        for (const float y : { -1.0f, 1.0f }) {
            const glm::vec4 world = backToWorld * glm::vec4(x, y, 0.5f, 1.0f);
            const glm::vec4 clip = kept * world;
            if (std::abs(clip.x) > limitX || std::abs(clip.y) > limitY)
                return false;
        }
    return true;
}
}

ShadowSchedule::Plan ShadowSchedule::plan(const ShadowCascades& fitted, const glm::vec3& towardsSun, bool staggered)
{
    const glm::vec3 direction = glm::length(towardsSun) > 1.0e-4f ? glm::normalize(towardsSun) : glm::vec3(0.0f, 1.0f, 0.0f);
    const std::uint64_t index = frame++;

    const bool everything = !staggered || !valid || fitted.depthRange != kept.depthRange || glm::dot(direction, light) < kLightCosine;

    Plan result;
    result.cascades = fitted;
    result.redraw = 0;
    for (std::uint32_t cascade = 0; cascade < kShadowCascadeCount; ++cascade) {
        bool redraw = everything;
        if (!redraw) {
            const bool due = (index + kPhase[cascade]) % kPeriod[cascade] == 0;
            redraw = due || !covers(kept.viewProj[cascade], fitted.viewProj[cascade], kSlackBlocks);
        }
        if (redraw) {
            result.redraw |= 1u << cascade;
            kept.viewProj[cascade] = fitted.viewProj[cascade];
        }
        result.cascades.viewProj[cascade] = kept.viewProj[cascade];
    }
    if (everything) {
        kept.depthRange = fitted.depthRange;
        light = direction;
    }
    valid = true;
    return result;
}
}
