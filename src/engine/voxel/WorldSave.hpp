#pragma once

#include "VoxelTypes.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <unordered_map>

namespace Engine::Voxel {

// The blocks that differ from the generated world, grouped by the 16x16 column
// they are in. Only these need saving: everything else comes from the seed.
class WorldEdits {
   public:
    using Column = std::unordered_map<Int3, BlockId, Int3Hash>;  // By world block position.

    void set(Int3 block, BlockId id);
    // Nullptr if nothing was changed in that column.
    const Column* column(int chunkX, int chunkZ) const;
    std::size_t size() const noexcept;
    const std::unordered_map<Int3, Column, Int3Hash>& columns() const noexcept { return byColumn; }

   private:
    std::unordered_map<Int3, Column, Int3Hash> byColumn;  // Keyed by (chunkX, 0, chunkZ).
};

// Replaces the file in one step, so an interrupted save keeps the previous one.
void saveWorld(const std::filesystem::path& path, std::uint32_t seed, const WorldEdits& edits);

// Empty if there is no file. Throws if the file is damaged or was saved for a
// different seed, so that it is never silently overwritten.
std::optional<WorldEdits> loadWorld(const std::filesystem::path& path, std::uint32_t seed);

}  // namespace Engine::Voxel
