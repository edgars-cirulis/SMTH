#include "WorldSave.hpp"

#include "Blocks.hpp"
#include "WorldGenerator.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace Engine::Voxel {
namespace {
constexpr std::array<char, 8> kMagic{ 'C', 'S', 'O', 'S', 'W', 'R', 'L', 'D' };
constexpr std::uint32_t kVersion = kGeneratorVersion;
constexpr std::size_t kHeaderBytes = kMagic.size() + 3 * 4;
constexpr std::size_t kRecordBytes = 3 * 4 + 2;
constexpr std::array<char, 4> kPlayerMagic{ 'P', 'L', 'Y', 'R' };
constexpr std::uint8_t kPlayerVersion = 1;
constexpr std::size_t kMaxHotbarSlots = 16;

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

void putDouble(std::string& out, double value)
{
    const auto bits = std::bit_cast<std::uint64_t>(value);
    put(out, static_cast<std::uint32_t>(bits & 0xffffffffu), 4);
    put(out, static_cast<std::uint32_t>(bits >> 32), 4);
}

void putFloat(std::string& out, float value)
{
    put(out, std::bit_cast<std::uint32_t>(value), 4);
}

double takeDouble(const std::vector<char>& in, std::size_t& at)
{
    const std::uint64_t low = take(in, at, 4);
    const std::uint64_t high = take(in, at, 4);
    return std::bit_cast<double>(low | (high << 32));
}

float takeFloat(const std::vector<char>& in, std::size_t& at)
{
    return std::bit_cast<float>(take(in, at, 4));
}

void putPlayer(std::string& out, const PlayerState& player)
{
    out.append(kPlayerMagic.begin(), kPlayerMagic.end());
    put(out, kPlayerVersion, 1);
    putDouble(out, player.x);
    putDouble(out, player.y);
    putDouble(out, player.z);
    putFloat(out, player.yaw);
    putFloat(out, player.pitch);
    putFloat(out, player.timeOfDayHours);
    put(out, player.flying ? 1u : 0u, 1);
    put(out, player.selectedSlot, 1);
    const std::size_t slots = std::min(player.hotbar.size(), kMaxHotbarSlots);
    put(out, static_cast<std::uint32_t>(slots), 1);
    for (std::size_t i = 0; i < slots; ++i)
        put(out, player.hotbar[i], 2);
}

std::optional<PlayerState> takePlayer(const std::vector<char>& in, std::size_t at)
{
    constexpr std::size_t kFixedBytes = 4 + 1 + 3 * 8 + 3 * 4 + 3;
    if (in.size() - at < kFixedBytes || !std::equal(kPlayerMagic.begin(), kPlayerMagic.end(), in.begin() + static_cast<std::ptrdiff_t>(at)))
        return std::nullopt;
    at += kPlayerMagic.size();
    if (take(in, at, 1) != kPlayerVersion)
        return std::nullopt;
    PlayerState player;
    player.x = takeDouble(in, at);
    player.y = takeDouble(in, at);
    player.z = takeDouble(in, at);
    player.yaw = takeFloat(in, at);
    player.pitch = takeFloat(in, at);
    player.timeOfDayHours = takeFloat(in, at);
    player.flying = take(in, at, 1) != 0;
    player.selectedSlot = static_cast<std::uint8_t>(take(in, at, 1));
    const std::size_t slots = take(in, at, 1);
    if (slots > kMaxHotbarSlots || in.size() - at != slots * 2)
        return std::nullopt;
    for (std::size_t i = 0; i < slots; ++i) {
        const BlockId id = static_cast<BlockId>(take(in, at, 2));
        if (id == Air || !isRegisteredBlock(id))
            return std::nullopt;
        player.hotbar.push_back(id);
    }

    const auto finite = [](double value) { return std::isfinite(value); };
    const bool inWorld = finite(player.x) && finite(player.y) && finite(player.z) && std::abs(player.x) <= WorldBorderBlocks &&
                         std::abs(player.z) <= WorldBorderBlocks && player.y >= WorldMinY && player.y <= WorldMaxY + 2;
    if (!inWorld || !finite(player.yaw) || !finite(player.pitch) || !finite(player.timeOfDayHours))
        return std::nullopt;
    if (!player.hotbar.empty() && player.selectedSlot >= player.hotbar.size())
        player.selectedSlot = 0;
    return player;
}
}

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

std::string encodeWorld(std::uint32_t seed, const WorldEdits& edits, const std::optional<PlayerState>& player)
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
    if (player)
        putPlayer(data, *player);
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
    std::filesystem::rename(temporary, path);
}

void saveWorld(const std::filesystem::path& path, std::uint32_t seed, const WorldEdits& edits, const std::optional<PlayerState>& player)
{
    writeWorldFile(path, encodeWorld(seed, edits, player));
}

std::optional<WorldEdits> loadWorld(const std::filesystem::path& path, std::uint32_t seed)
{
    if (std::optional<WorldSave> save = loadWorldSave(path, seed))
        return std::move(save->edits);
    return std::nullopt;
}

std::optional<WorldSave> loadWorldSave(const std::filesystem::path& path, std::uint32_t seed)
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
    const std::size_t recordsEnd = kHeaderBytes + count * kRecordBytes;
    if (count > (data.size() - kHeaderBytes) / kRecordBytes || data.size() < recordsEnd)
        throw fail("it is truncated");
    if (data.size() != recordsEnd &&
        (data.size() - recordsEnd < kPlayerMagic.size() ||
         !std::equal(kPlayerMagic.begin(), kPlayerMagic.end(), data.begin() + static_cast<std::ptrdiff_t>(recordsEnd))))
        throw fail("it has extra data");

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
    WorldSave save{ std::move(edits), std::nullopt };
    if (data.size() != recordsEnd)
        save.player = takePlayer(data, recordsEnd);
    return save;
}
}
