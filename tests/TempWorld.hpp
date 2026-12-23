#pragma once

#include "engine/voxel/WorldStorage.hpp"

#include <cassert>
#include <filesystem>
#include <string>
#include <system_error>

namespace Engine::Voxel::Testing {
class TempFolder {
   public:
    explicit TempFolder(const std::string& name) : folder(std::filesystem::temp_directory_path() / name) { clear(); }
    ~TempFolder() { clear(); }

    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;

    const std::filesystem::path& path() const noexcept { return folder; }

   private:
    void clear()
    {
        std::error_code ignored;
        std::filesystem::remove_all(folder, ignored);
    }

    std::filesystem::path folder;
};

inline BlockId savedBlock(WorldStorage& storage, int x, int y, int z)
{
    const int chunkX = floorDiv(x, ChunkSize);
    const int chunkZ = floorDiv(z, ChunkSize);
    const std::optional<std::string> data = storage.readColumn(chunkX, chunkZ);
    assert(data);
    const std::optional<SavedColumn> column = decodeColumn(*data, chunkX, chunkZ);
    assert(column);
    for (const auto& [coord, chunk] : column->chunks)
        if (coord.y == floorDiv(y, ChunkSize))
            return chunk.get(floorMod(x, ChunkSize), floorMod(y, ChunkSize), floorMod(z, ChunkSize));
    return Air;
}
}
