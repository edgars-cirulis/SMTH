#include "WorldSave.hpp"

#include "Blocks.hpp"
#include "WorldGenerator.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace Engine::Voxel {

namespace {

// Layout, all little-endian: magic, u32 version, u32 seed, u32 count, then
// count records of i32 x, i32 y, i32 z, u16 block. The version is the generator's
// (kGeneratorVersion): the edits only make sense in the terrain they were made in.
// Keep the original save signature so existing CSOS world edits remain readable after the ARKVION rebrand.
constexpr std::array<char, 8> kMagic{ 'C', 'S', 'O', 'S', 'W', 'R', 'L', 'D' };
constexpr std::uint32_t kVersion = kGeneratorVersion;
constexpr std::size_t kHeaderBytes = kMagic.size() + 3 * 4;
constexpr std::size_t kRecordBytes = 3 * 4 + 2;

void put(std::string& out, std::uint32_t value, int bytes)
{
    for (int i = 0; i < bytes; ++i)
        out.push_back(static_cast<char>((value >> (8 * i)) & 0xffu));
}

std::uint32_t take(const std::vector<char>& in, std::size_t& at, int bytes)
{
    std::uint32_t value = 0;
    for (int i = 0; i < bytes; ++i)
        value |= static_cast<std::uint32_t>(static_cast<unsigned char>(in[at++])) << (8 * i);
    return value;
}

}  // namespace

void WorldEdits::set(Int3 block, BlockId id)
{
    byColumn[{ floorDiv(block.x, ChunkSize), 0, floorDiv(block.z, ChunkSize) }].insert_or_assign(block, id);
}

const WorldEdits::Column* WorldEdits::column(int chunkX, int chunkZ) const
{
    const auto found = byColumn.find({ chunkX, 0, chunkZ });
    return found == byColumn.end() ? nullptr : &found->second;
}

std::size_t WorldEdits::size() const noexcept
{
    std::size_t count = 0;
    for (const auto& [coord, blocks] : byColumn)
        count += blocks.size();
    return count;
}

std::string encodeWorld(std::uint32_t seed, const WorldEdits& edits)
{
    std::string data;
    data.reserve(kHeaderBytes + edits.size() * kRecordBytes);
    data.append(kMagic.begin(), kMagic.end());
    put(data, kVersion, 4);
    put(data, seed, 4);
    put(data, static_cast<std::uint32_t>(edits.size()), 4);
    for (const auto& [coord, blocks] : edits.columns()) {
        for (const auto& [position, id] : blocks) {
            put(data, static_cast<std::uint32_t>(position.x), 4);
            put(data, static_cast<std::uint32_t>(position.y), 4);
            put(data, static_cast<std::uint32_t>(position.z), 4);
            put(data, id, 2);
        }
    }
    return data;
}

void writeWorldFile(const std::filesystem::path& path, std::string_view data)
{
    std::filesystem::path temporary = path;
    temporary += ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file.write(data.data(), static_cast<std::streamsize>(data.size()));
        file.close();
        if (!file)
            throw std::runtime_error("Unable to write " + temporary.string());
    }
#ifdef _WIN32
    // std::filesystem::rename does not replace an existing destination on Windows. Autosaves
    // repeatedly replace world.sav, so use the native replace-existing operation atomically.
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD error = GetLastError();
        throw std::runtime_error("Unable to replace " + path.string() + " (Windows error " + std::to_string(error) + ")");
    }
#else
    // POSIX rename atomically replaces an existing destination on the same filesystem.
    std::filesystem::rename(temporary, path);
#endif
}

void saveWorld(const std::filesystem::path& path, std::uint32_t seed, const WorldEdits& edits)
{
    writeWorldFile(path, encodeWorld(seed, edits));
}

std::optional<WorldEdits> loadWorld(const std::filesystem::path& path, std::uint32_t seed)
{
    if (!std::filesystem::exists(path))
        return std::nullopt;

    const auto fail = [&](const char* why) { return std::runtime_error("Cannot load " + path.string() + ": " + why); };

    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw fail("it cannot be opened");
    const std::vector<char> data{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
    if (data.size() < kHeaderBytes || !std::equal(kMagic.begin(), kMagic.end(), data.begin()))
        throw fail("it is not a world save");

    std::size_t at = kMagic.size();
    if (const std::uint32_t version = take(data, at, 4); version != kVersion) {
        if (version < kVersion)
            throw OutdatedWorldSave("Cannot load " + path.string() + ": it was made for an older version of the terrain");
        throw fail("it was written by a newer version of the game");
    }
    if (take(data, at, 4) != seed)
        throw fail("it belongs to a different world seed");
    const std::size_t count = take(data, at, 4);
    if ((data.size() - kHeaderBytes) % kRecordBytes != 0 || (data.size() - kHeaderBytes) / kRecordBytes != count)
        throw fail("it is truncated or has extra data");

    WorldEdits edits;
    for (std::size_t i = 0; i < count; ++i) {
        Int3 position;
        position.x = static_cast<std::int32_t>(take(data, at, 4));
        position.y = static_cast<std::int32_t>(take(data, at, 4));
        position.z = static_cast<std::int32_t>(take(data, at, 4));
        const BlockId id = static_cast<BlockId>(take(data, at, 2));
        const bool inWorld = position.x >= -WorldBorderBlocks && position.x <= WorldBorderBlocks && position.z >= -WorldBorderBlocks &&
                             position.z <= WorldBorderBlocks && position.y >= WorldMinY && position.y <= WorldMaxY;
        if (!inWorld || !isRegisteredBlock(id))
            throw fail("it contains an invalid block");
        edits.set(position, id);
    }
    return edits;
}

}  // namespace Engine::Voxel
