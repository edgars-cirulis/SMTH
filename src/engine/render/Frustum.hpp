#pragma once

#include <array>
#include <glm/glm.hpp>

namespace Engine::Render {
class Frustum {
   public:
    explicit Frustum(const glm::mat4& viewProj)
    {
        const glm::mat4 rows = glm::transpose(viewProj);
        planes = { rows[3] + rows[0], rows[3] - rows[0], rows[3] + rows[1], rows[3] - rows[1], rows[2], rows[3] - rows[2] };
    }

    bool intersects(const glm::vec3& boxMin, const glm::vec3& boxMax) const
    {
        for (const glm::vec4& plane : planes) {
            const glm::vec3 normal{ plane };
            const glm::vec3 farthest = glm::mix(boxMin, boxMax, glm::greaterThanEqual(normal, glm::vec3(0.0f)));
            if (glm::dot(normal, farthest) + plane.w < 0.0f)
                return false;
        }
        return true;
    }

   private:
    std::array<glm::vec4, 6> planes;
};
}
