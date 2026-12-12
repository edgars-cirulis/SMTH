#include <cassert>
#include <stdexcept>
#include "engine/scene/Components.hpp"
#include "engine/scene/Registry.hpp"
#include "engine/scene/TransformSystem.hpp"
int main()
{
    Engine::Registry r;
    auto p = r.create(), c = r.create();
    auto& pt = r.emplace<Engine::TransformComponent>(p);
    pt.position = { 2, 0, 0 };
    auto& ct = r.emplace<Engine::TransformComponent>(c);
    ct.position = { 0, 3, 0 };
    r.emplace<Engine::MeshRendererComponent>(c);
    Engine::TransformSystem::setParent(r, c, p);
    Engine::TransformSystem::updateWorldTransforms(r);
    assert(r.get<Engine::TransformComponent>(c).worldMatrix[3][0] == 2.0f);
    assert(r.get<Engine::TransformComponent>(c).worldMatrix[3][1] == 3.0f);
    int count = 0;
    r.each<Engine::TransformComponent, Engine::MeshRendererComponent>([&](auto, auto&, auto&) { ++count; });
    assert(count == 1);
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
