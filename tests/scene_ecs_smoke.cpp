// These smoke tests use assert for both checks and setup; keep assertions
// active even when the project is configured as Release/RelWithDebInfo.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include <cassert>
#include <stdexcept>
#include "engine/scene/Components.hpp"
#include "engine/scene/Registry.hpp"
#include "engine/scene/TransformSystem.hpp"
struct TestTag {
    int value = 0;
};
int main()
{
    Engine::Registry r;
    auto p = r.create(), c = r.create();
    auto& pt = r.emplace<Engine::TransformComponent>(p);
    pt.position = { 2, 0, 0 };
    auto& ct = r.emplace<Engine::TransformComponent>(c);
    ct.position = { 0, 3, 0 };
    r.emplace<TestTag>(c);
    Engine::TransformSystem::setParent(r, c, p);
    Engine::TransformSystem::updateWorldTransforms(r);
    assert(r.get<Engine::TransformComponent>(c).worldMatrix[3][0] == 2.0f);
    assert(r.get<Engine::TransformComponent>(c).worldMatrix[3][1] == 3.0f);
    int count = 0;
    r.each<Engine::TransformComponent, TestTag>([&](auto, auto&, auto&) { ++count; });
    assert(count == 1);

    // A zero-length quaternion must not inject NaNs into an entity transform.
    const auto zeroRotationEntity = r.create();
    auto& zeroRotation = r.emplace<Engine::TransformComponent>(zeroRotationEntity);
    zeroRotation.rotation = glm::quat(0.0f, 0.0f, 0.0f, 0.0f);
    Engine::TransformSystem::updateWorldTransforms(r);
    const glm::mat4& safeWorld = r.get<Engine::TransformComponent>(zeroRotationEntity).worldMatrix;
    assert(safeWorld[0][0] == 1.0f && safeWorld[1][1] == 1.0f && safeWorld[2][2] == 1.0f);

    bool mutationRejected = false;
    r.each<Engine::TransformComponent>([&](auto, auto&) {
        try {
            (void)r.create();
        } catch (const std::logic_error&) {
            mutationRejected = true;
        }
    });
    assert(mutationRejected);

    bool cycleRejected = false;
    try {
        Engine::TransformSystem::setParent(r, p, c);
    } catch (const std::invalid_argument&) {
        cycleRejected = true;
    }
    assert(cycleRejected);
    auto stale = p;
    Engine::TransformSystem::destroySubtree(r, p);
    assert(r.entityCount() == 0 && !r.aliveEntity(stale));
    auto reused = r.create();
    assert(reused.index == stale.index && reused.generation != stale.generation);
    assert(!r.aliveEntity(stale));
}
