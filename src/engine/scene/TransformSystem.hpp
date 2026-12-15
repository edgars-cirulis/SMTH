#pragma once

#include "Components.hpp"
#include "Registry.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace Engine {

class TransformSystem {
    enum class Visit : std::uint8_t { Unvisited, Visiting, Complete };

   public:
    static void setParent(Registry& registry, Entity child, Entity parent)
    {
        if (!registry.has<TransformComponent>(child))
            throw std::invalid_argument("Child entity has no TransformComponent");
        if (parent && !registry.has<TransformComponent>(parent))
            throw std::invalid_argument("Parent entity has no TransformComponent");
        if (child == parent)
            throw std::invalid_argument("An entity cannot parent itself");

        // Reject cycles before changing the hierarchy.
        Entity cursor = parent;
        while (cursor) {
            if (cursor == child)
                throw std::invalid_argument("Transform hierarchy cycle detected");
            const auto& t = registry.get<TransformComponent>(cursor);
            cursor = t.parent;
            if (cursor && !registry.aliveEntity(cursor))
                throw std::logic_error("Transform hierarchy contains a stale parent");
        }
        registry.get<TransformComponent>(child).parent = parent;
    }

    // Explicit subtree destruction avoids leaving children with stale parent handles.
    static void destroySubtree(Registry& registry, Entity root)
    {
        if (!registry.aliveEntity(root))
            return;
        std::vector<Entity> children;
        registry.each<TransformComponent>([&](Entity candidate, TransformComponent& transform) {
            if (transform.parent == root)
                children.push_back(candidate);
        });
        for (Entity child : children)
            destroySubtree(registry, child);
        registry.destroy(root);
    }

    static void updateWorldTransforms(Registry& registry)
    {
        // Index-addressed scratch storage avoids per-entity hash lookups. The vector
        // is local to this update so no stale state survives entity destruction/reuse.
        std::vector<Visit> visits(registry.entityCapacity(), Visit::Unvisited);
        registry.each<TransformComponent>([&](Entity entity, TransformComponent&) { updateOne(registry, entity, visits); });
    }

   private:
    static glm::mat4 localMatrix(const TransformComponent& t)
    {
        const float rotationLength2 =
            t.rotation.w * t.rotation.w + t.rotation.x * t.rotation.x + t.rotation.y * t.rotation.y + t.rotation.z * t.rotation.z;
        const float inverseRotationLength =
            std::isfinite(rotationLength2) && rotationLength2 > 1.0e-12f ? 1.0f / std::sqrt(rotationLength2) : 0.0f;
        const glm::quat safeRotation =
            inverseRotationLength > 0.0f ? t.rotation * inverseRotationLength : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        const glm::mat4 translation = glm::translate(glm::mat4(1.0f), t.position);
        const glm::mat4 rotation = glm::mat4_cast(safeRotation);
        const glm::mat4 scaling = glm::scale(glm::mat4(1.0f), t.scale);
        return translation * rotation * scaling;
    }

    static const glm::mat4& updateOne(Registry& registry, Entity entity, std::vector<Visit>& visits)
    {
        Visit& state = visits[entity.index];
        if (state == Visit::Visiting)
            throw std::logic_error("Cycle found while evaluating transform hierarchy");
        if (state == Visit::Complete)
            return registry.get<TransformComponent>(entity).worldMatrix;
        state = Visit::Visiting;
        auto& transform = registry.get<TransformComponent>(entity);
        const glm::mat4 local = localMatrix(transform);
        if (transform.parent) {
            if (!registry.aliveEntity(transform.parent) || !registry.has<TransformComponent>(transform.parent))
                throw std::logic_error("Transform has an invalid parent; detach it before destroying the parent");
            transform.worldMatrix = updateOne(registry, transform.parent, visits) * local;
        } else {
            transform.worldMatrix = local;
        }
        state = Visit::Complete;
        return transform.worldMatrix;
    }
};

}  // namespace Engine
