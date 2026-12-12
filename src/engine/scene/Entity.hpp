#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>

namespace Engine {

struct Entity {
    static constexpr std::uint32_t InvalidIndex = std::numeric_limits<std::uint32_t>::max();

    std::uint32_t index = InvalidIndex;
    std::uint32_t generation = 0;

    [[nodiscard]] constexpr bool valid() const noexcept { return index != InvalidIndex; }
    explicit constexpr operator bool() const noexcept { return valid(); }

    friend constexpr bool operator==(Entity, Entity) noexcept = default;
};

}  // namespace Engine

namespace std {
template <>
struct hash<Engine::Entity> {
    size_t operator()(Engine::Entity e) const noexcept { return (static_cast<size_t>(e.generation) << 32u) ^ static_cast<size_t>(e.index); }
};
}  // namespace std
