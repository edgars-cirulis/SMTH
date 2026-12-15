#pragma once

#include "Entity.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <tuple>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Engine {

// Compact sparse-set ECS. Components are stored densely for cache-friendly iteration.
class Registry {
    struct IStorage {
        virtual ~IStorage() = default;
        virtual void erase(Entity entity) = 0;
        [[nodiscard]] virtual bool contains(Entity entity) const = 0;
    };

    template <class T>
    struct Storage final : IStorage {
        static_assert(std::is_nothrow_move_constructible_v<T>,
                      "ECS components must be nothrow move constructible for stable sparse-set storage");
        static_assert(std::is_nothrow_move_assignable_v<T>, "ECS components must be nothrow move assignable for swap-remove");
        static_assert(std::is_nothrow_destructible_v<T>, "ECS component destructors must be noexcept");

        std::vector<std::uint32_t> sparse;
        std::vector<Entity> entities;
        std::vector<T> components;

        [[nodiscard]] bool contains(Entity e) const override
        {
            return e.index < sparse.size() && sparse[e.index] != 0 && sparse[e.index] - 1 < entities.size() &&
                   entities[sparse[e.index] - 1] == e;
        }
        void erase(Entity e) override
        {
            if (!contains(e))
                return;
            const std::size_t dense = sparse[e.index] - 1;
            const std::size_t last = components.size() - 1;
            if (dense != last) {
                components[dense] = std::move(components[last]);
                entities[dense] = entities[last];
                sparse[entities[dense].index] = static_cast<std::uint32_t>(dense + 1);
            }
            components.pop_back();
            entities.pop_back();
            sparse[e.index] = 0;
        }
        template <class... Args>
        T& emplace(Entity e, Args&&... args)
        {
            if (contains(e))
                throw std::logic_error("Entity already has this component");
            if (sparse.size() <= e.index)
                sparse.resize(static_cast<std::size_t>(e.index) + 1, 0);
            // Reserve both dense arrays before constructing the component. Once
            // construction succeeds, pushing this trivial Entity cannot allocate
            // or throw, so the sparse index and both dense arrays stay in sync.
            components.reserve(components.size() + 1);
            entities.reserve(entities.size() + 1);
            components.emplace_back(std::forward<Args>(args)...);
            entities.push_back(e);
            sparse[e.index] = static_cast<std::uint32_t>(components.size());
            return components.back();
        }
        T& get(Entity e)
        {
            if (!contains(e))
                throw std::out_of_range("Component not found");
            return components[sparse[e.index] - 1];
        }
        const T& get(Entity e) const
        {
            if (!contains(e))
                throw std::out_of_range("Component not found");
            return components[sparse[e.index] - 1];
        }
    };

   public:
    [[nodiscard]] Entity create()
    {
        ensureNotIterating("create");
        std::uint32_t index;
        if (!freeIndices.empty()) {
            index = freeIndices.back();
            freeIndices.pop_back();
        } else {
            if (generations.size() >= Entity::InvalidIndex)
                throw std::overflow_error("Entity capacity exhausted");
            index = static_cast<std::uint32_t>(generations.size());
            const std::size_t nextSize = generations.size() + 1;
            // Reserve both arrays before changing either size so allocation
            // failure cannot leave entity generations and alive flags misaligned.
            generations.reserve(nextSize);
            alive.reserve(nextSize);
            generations.push_back(1);
            alive.push_back(false);
        }
        alive[index] = true;
        ++aliveCount;
        return { index, generations[index] };
    }

    void destroy(Entity e)
    {
        ensureNotIterating("destroy");
        validate(e);
        // Reserve the reusable index first; component erasure is noexcept by
        // the Storage<T> requirements below, so destruction remains atomic.
        freeIndices.push_back(e.index);
        for (auto& [_, storage] : storages)
            storage->erase(e);
        alive[e.index] = false;
        ++generations[e.index];
        if (generations[e.index] == 0)
            ++generations[e.index];
        --aliveCount;
    }

    [[nodiscard]] bool aliveEntity(Entity e) const noexcept
    {
        return e.valid() && e.index < alive.size() && alive[e.index] && generations[e.index] == e.generation;
    }
    [[nodiscard]] std::size_t entityCount() const noexcept { return aliveCount; }
    [[nodiscard]] std::size_t entityCapacity() const noexcept { return generations.size(); }

    template <class T, class... Args>
    T& emplace(Entity e, Args&&... args)
    {
        ensureNotIterating("emplace");
        validate(e);
        return storage<T>().emplace(e, std::forward<Args>(args)...);
    }
    template <class T>
    T& get(Entity e)
    {
        validate(e);
        // Preserve the mutable storage overload: a non-const Registry must
        // return T&, while the const overload below returns const T&.
        auto* pool = findStorage<T>();
        if (!pool)
            throw std::out_of_range("Component not found");
        return pool->get(e);
    }
    template <class T>
    const T& get(Entity e) const
    {
        validate(e);
        const auto* pool = findStorage<T>();
        if (!pool)
            throw std::out_of_range("Component not found");
        return pool->get(e);
    }
    template <class T>
    [[nodiscard]] bool has(Entity e) const
    {
        if (!aliveEntity(e))
            return false;
        const auto* pool = findStorage<T>();
        return pool && pool->contains(e);
    }
    template <class T>
    void remove(Entity e)
    {
        ensureNotIterating("remove");
        validate(e);
        if (auto* s = findStorage<T>())
            s->erase(e);
    }

    // Structural changes (emplace/remove/destroy) are not allowed inside fn because
    // they can invalidate the dense storage currently being iterated.
    template <class... Components, class Fn>
    void each(Fn&& fn)
    {
        static_assert(sizeof...(Components) > 0);
        using First = std::tuple_element_t<0, std::tuple<Components...>>;
        auto* iterationPool = findStorage<First>();
        if (!iterationPool)
            return;
        // Structural mutation is rejected while any each() callback is active,
        // rather than relying on a comment to prevent vector invalidation.
        struct IterationGuard {
            Registry& registry;
            explicit IterationGuard(Registry& value) : registry(value) { ++registry.iterationDepth; }
            ~IterationGuard() { --registry.iterationDepth; }
        } guard(*this);

        // Iterate a dense pool and test membership in the remaining pools in O(1).
        for (Entity e : iterationPool->entities) {
            if ((has<Components>(e) && ...))
                fn(e, get<Components>(e)...);
        }
    }

   private:
    void ensureNotIterating(const char* operation) const
    {
        if (iterationDepth != 0)
            throw std::logic_error(std::string("Registry structural operation '") + operation + "' is not allowed inside each() callbacks");
    }

    void validate(Entity e) const
    {
        if (!aliveEntity(e))
            throw std::invalid_argument("Invalid or stale entity handle");
    }
    template <class T>
    Storage<T>& storage()
    {
        const std::type_index key(typeid(T));
        auto it = storages.find(key);
        if (it == storages.end())
            it = storages.emplace(key, std::make_unique<Storage<T>>()).first;
        return *static_cast<Storage<T>*>(it->second.get());
    }
    template <class T>
    Storage<T>* findStorage()
    {
        auto it = storages.find(std::type_index(typeid(T)));
        return it == storages.end() ? nullptr : static_cast<Storage<T>*>(it->second.get());
    }
    template <class T>
    const Storage<T>* findStorage() const
    {
        auto it = storages.find(std::type_index(typeid(T)));
        return it == storages.end() ? nullptr : static_cast<const Storage<T>*>(it->second.get());
    }

    std::vector<std::uint32_t> generations;
    std::vector<bool> alive;
    std::vector<std::uint32_t> freeIndices;
    std::unordered_map<std::type_index, std::unique_ptr<IStorage>> storages;
    std::size_t aliveCount = 0;
    std::size_t iterationDepth = 0;
};

}  // namespace Engine
