#pragma once

#include "VoxelChunk.hpp"
#include "WorldSave.hpp"

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Engine::Voxel {
inline constexpr int kRegionWidth = 32;
inline constexpr int kColumnChunkCount = WorldMaxChunkY - WorldMinChunkY + 1;

using ColumnChunks = std::array<const VoxelChunk*, kColumnChunkCount>;
struct SavedColumn {
    std::vector<std::pair<Int3, VoxelChunk>> chunks;
    std::vector<Int3> active;
};

std::string encodeColumn(int chunkX, int chunkZ, const ColumnChunks& chunks, const std::vector<Int3>& active = {});
std::optional<SavedColumn> decodeColumn(std::string_view data, int chunkX, int chunkZ);

struct LevelData {
    std::uint32_t seed = 0;
    std::uint32_t generatorVersion = 0;
    std::int64_t lastPlayed = 0;
    std::optional<PlayerState> player;
};

class RegionFile;

class WorldStorage {
   public:
    explicit WorldStorage(std::filesystem::path directory);
    ~WorldStorage();

    WorldStorage(const WorldStorage&) = delete;
    WorldStorage& operator=(const WorldStorage&) = delete;

    const std::filesystem::path& directory() const noexcept { return root; }

    bool hasLevelFiles() const;
    std::optional<LevelData> readLevel() const;
    void writeLevel(const LevelData& level);

    std::optional<std::string> readColumn(int chunkX, int chunkZ);
    void writeColumn(int chunkX, int chunkZ, std::string data);
    void noteDamaged(int chunkX, int chunkZ);

    bool flush();
    std::string lastError() const;
    std::size_t pendingWrites() const;
    std::size_t damagedColumns() const noexcept { return damaged.load(); }

   private:
    struct PendingColumn {
        int x = 0;
        int z = 0;
        std::string data;
        std::uint64_t version = 0;
    };

    static std::uint64_t columnKey(int x, int z) noexcept;
    std::filesystem::path regionPath(int regionX, int regionZ) const;
    RegionFile& region(int regionX, int regionZ);
    void writeColumnNow(const PendingColumn& column);
    void writeLevelFile(const LevelData& level) const;
    void writerLoop();

    std::filesystem::path root;

    mutable std::mutex stateMutex;
    std::condition_variable wake;
    std::condition_variable idle;
    std::unordered_map<std::uint64_t, PendingColumn> pending;
    std::optional<LevelData> pendingLevel;
    std::uint64_t nextVersion = 1;
    std::uint64_t failures = 0;
    std::string error;
    bool busy = false;
    bool blocked = false;
    bool stopping = false;

    std::mutex ioMutex;
    std::unordered_map<std::uint64_t, std::unique_ptr<RegionFile>> regions;
    std::atomic<std::size_t> damaged{ 0 };

    std::thread writer;
};
}
