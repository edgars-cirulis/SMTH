#pragma once

#include "VoxelTypes.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Engine::Voxel {
class WorldEdits {
   public:
    using Column = std::unordered_map<Int3, BlockId, Int3Hash>;

    void set(Int3 block, BlockId id);
    const Column* column(int chunkX, int chunkZ) const;
    std::size_t size() const noexcept;
    const std::unordered_map<Int3, Column, Int3Hash>& columns() const noexcept { return byColumn; }

   private:
    std::unordered_map<Int3, Column, Int3Hash> byColumn;
};

struct PlayerState {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    float yaw = 0.0f;
    float pitch = 0.0f;
    bool flying = false;
    std::uint8_t selectedSlot = 0;
    std::vector<BlockId> hotbar;
    float timeOfDayHours = 12.0f;
};

void appendPlayerState(std::string& out, const PlayerState& player);
std::optional<PlayerState> parsePlayerState(std::string_view data);

struct WorldSave {
    WorldEdits edits;
    std::optional<PlayerState> player;
};

class OutdatedWorldSave : public std::runtime_error {
   public:
    using std::runtime_error::runtime_error;
};

std::string encodeWorld(std::uint32_t seed, const WorldEdits& edits, const std::optional<PlayerState>& player = std::nullopt);

void writeWorldFile(const std::filesystem::path& path, std::string_view data);

void saveWorld(const std::filesystem::path& path,
               std::uint32_t seed,
               const WorldEdits& edits,
               const std::optional<PlayerState>& player = std::nullopt);

std::optional<WorldSave> loadWorldSave(const std::filesystem::path& path, std::uint32_t seed);
std::optional<WorldEdits> loadWorld(const std::filesystem::path& path, std::uint32_t seed);
}
