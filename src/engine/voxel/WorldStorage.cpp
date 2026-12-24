#include "WorldStorage.hpp"

#include "Blocks.hpp"
#include "ByteIo.hpp"

#include "engine/core/Log.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <exception>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <system_error>

namespace Engine::Voxel {
namespace {
constexpr std::size_t kSectorBytes = 4096;
constexpr std::size_t kHeaderSectors = 2;
constexpr std::size_t kSlotsPerRegion = static_cast<std::size_t>(kRegionWidth) * kRegionWidth;
constexpr std::size_t kMaxSectorsPerColumn = 255;
constexpr std::size_t kMaxOpenRegions = 16;
constexpr std::size_t kRecordOverhead = 4 + 1 + 4;
constexpr std::uint8_t kStoredRaw = 0;

constexpr std::uint8_t kColumnFormat = 1;
constexpr int kMaxPalette = ChunkBlockCount;

constexpr std::array<char, 8> kLevelMagic{ 'A', 'R', 'K', 'L', 'E', 'V', 'E', 'L' };
constexpr std::uint32_t kLevelFormat = 2;
constexpr std::uint32_t kFirstLevelFormat = 1;
constexpr const char* kLevelName = "level.dat";
constexpr const char* kLevelBackupName = "level.dat_old";
constexpr const char* kRegionFolder = "region";

int bitsFor(std::size_t paletteSize) noexcept
{
    return paletteSize <= 1 ? 0 : static_cast<int>(std::bit_width(paletteSize - 1));
}

void encodeChunk(std::string& out, const VoxelChunk& chunk)
{
    thread_local std::vector<std::int16_t> paletteSlot(static_cast<std::size_t>(std::numeric_limits<BlockId>::max()) + 1, -1);
    thread_local std::array<std::uint16_t, ChunkBlockCount> indices{};

    std::vector<BlockId> palette;
    palette.reserve(32);
    const auto& blocks = chunk.data();
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        std::int16_t& slot = paletteSlot[blocks[i]];
        if (slot < 0) {
            slot = static_cast<std::int16_t>(palette.size());
            palette.push_back(blocks[i]);
        }
        indices[i] = static_cast<std::uint16_t>(slot);
    }
    for (const BlockId id : palette)
        paletteSlot[id] = -1;

    putBytes(out, palette.size(), 2);
    for (const BlockId id : palette)
        putBytes(out, id, 2);

    const int bits = bitsFor(palette.size());
    if (bits == 0)
        return;
    std::uint64_t buffer = 0;
    int filled = 0;
    for (const std::uint16_t index : indices) {
        buffer |= static_cast<std::uint64_t>(index) << filled;
        filled += bits;
        while (filled >= 8) {
            out.push_back(static_cast<char>(buffer & 0xffu));
            buffer >>= 8;
            filled -= 8;
        }
    }
}

bool decodeChunk(std::string_view in, std::size_t& at, VoxelChunk& chunk)
{
    if (in.size() - at < 2)
        return false;
    const std::size_t paletteSize = static_cast<std::size_t>(takeBytes(in, at, 2));
    if (paletteSize < 1 || paletteSize > static_cast<std::size_t>(kMaxPalette) || in.size() - at < paletteSize * 2)
        return false;
    std::vector<BlockId> palette(paletteSize);
    for (BlockId& id : palette) {
        id = static_cast<BlockId>(takeBytes(in, at, 2));
        if (!isRegisteredBlock(id))
            return false;
    }

    std::array<BlockId, ChunkBlockCount> blocks;
    const int bits = bitsFor(paletteSize);
    if (bits == 0) {
        blocks.fill(palette[0]);
    } else {
        const std::size_t packedBytes = static_cast<std::size_t>(ChunkBlockCount) * static_cast<std::size_t>(bits) / 8;
        if (in.size() - at < packedBytes)
            return false;
        const std::uint32_t mask = (1u << bits) - 1u;
        std::uint64_t buffer = 0;
        int filled = 0;
        for (BlockId& block : blocks) {
            while (filled < bits) {
                buffer |= static_cast<std::uint64_t>(static_cast<unsigned char>(in[at++])) << filled;
                filled += 8;
            }
            const std::uint32_t index = static_cast<std::uint32_t>(buffer & mask);
            buffer >>= bits;
            filled -= bits;
            if (index >= paletteSize)
                return false;
            block = palette[index];
        }
    }
    chunk.assignBlocks(blocks.data());
    return true;
}

std::string levelBytes(const LevelData& level)
{
    std::string out;
    out.append(kLevelMagic.begin(), kLevelMagic.end());
    putBytes(out, kLevelFormat, 4);
    putBytes(out, level.seed, 4);
    putBytes(out, level.generatorVersion, 4);
    putBytes(out, static_cast<std::uint64_t>(level.lastPlayed), 8);
    putBytes(out, level.player ? 1u : 0u, 1);
    std::string player;
    if (level.player)
        appendPlayerState(player, *level.player);
    putBytes(out, player.size(), 4);
    out += player;
    putBytes(out, level.game.size(), 4);
    out += level.game;
    putBytes(out, crc32(out), 4);
    return out;
}

std::optional<LevelData> parseLevel(const std::string& data)
{
    constexpr std::size_t kFixedBytes = 8 + 4 + 4 + 4 + 8 + 1 + 4;
    if (data.size() < kFixedBytes || !std::equal(kLevelMagic.begin(), kLevelMagic.end(), data.begin()))
        return std::nullopt;
    const std::string_view body(data.data(), data.size() - 4);
    std::size_t tail = body.size();
    if (takeBytes(data, tail, 4) != crc32(body))
        return std::nullopt;
    std::size_t at = kLevelMagic.size();
    const std::uint64_t format = takeBytes(body, at, 4);
    if (format < kFirstLevelFormat || format > kLevelFormat)
        return std::nullopt;
    LevelData level;
    level.seed = static_cast<std::uint32_t>(takeBytes(body, at, 4));
    level.generatorVersion = static_cast<std::uint32_t>(takeBytes(body, at, 4));
    level.lastPlayed = static_cast<std::int64_t>(takeBytes(body, at, 8));
    const bool hasPlayer = takeBytes(body, at, 1) != 0;
    if (format == kFirstLevelFormat) {
        if (hasPlayer)
            level.player = parsePlayerState(body.substr(at));
        else if (at != body.size())
            return std::nullopt;
        return level;
    }
    const auto takeBlock = [&]() -> std::optional<std::string_view> {
        if (body.size() - at < 4)
            return std::nullopt;
        const std::size_t size = takeBytes(body, at, 4);
        if (body.size() - at < size)
            return std::nullopt;
        const std::string_view block = body.substr(at, size);
        at += size;
        return block;
    };
    const std::optional<std::string_view> player = takeBlock();
    const std::optional<std::string_view> game = takeBlock();
    if (!player || !game || at != body.size())
        return std::nullopt;
    if (hasPlayer)
        level.player = parsePlayerState(*player);
    level.game = std::string(*game);
    return level;
}

std::optional<std::string> readWholeFile(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return std::nullopt;
    std::string data{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
    if (file.bad())
        return std::nullopt;
    return data;
}

std::size_t slotOf(int chunkX, int chunkZ) noexcept
{
    return static_cast<std::size_t>(floorMod(chunkZ, kRegionWidth) * kRegionWidth + floorMod(chunkX, kRegionWidth));
}
}

std::string encodeColumn(int chunkX, int chunkZ, const ColumnChunks& chunks, const std::vector<Int3>& active)
{
    std::uint32_t mask = 0;
    for (std::size_t i = 0; i < chunks.size(); ++i)
        if (chunks[i])
            mask |= 1u << i;

    std::string out;
    out.reserve(32 * 1024);
    putBytes(out, kColumnFormat, 1);
    putBytes(out, static_cast<std::uint32_t>(chunkX), 4);
    putBytes(out, static_cast<std::uint32_t>(chunkZ), 4);
    putBytes(out, mask, 4);
    for (const VoxelChunk* chunk : chunks)
        if (chunk)
            encodeChunk(out, *chunk);
    putBytes(out, active.size(), 4);
    for (const Int3& cell : active) {
        putBytes(out, static_cast<std::uint32_t>(floorMod(cell.x, ChunkSize) | (floorMod(cell.z, ChunkSize) << 4)), 1);
        putBytes(out, static_cast<std::uint32_t>(cell.y - WorldMinY), 2);
    }
    return out;
}

std::optional<SavedColumn> decodeColumn(std::string_view data, int chunkX, int chunkZ)
{
    constexpr std::size_t kHeaderBytes = 1 + 4 + 4 + 4;
    if (data.size() < kHeaderBytes)
        return std::nullopt;
    std::size_t at = 0;
    if (takeBytes(data, at, 1) != kColumnFormat)
        return std::nullopt;
    if (static_cast<std::int32_t>(takeBytes(data, at, 4)) != chunkX || static_cast<std::int32_t>(takeBytes(data, at, 4)) != chunkZ)
        return std::nullopt;
    const std::uint32_t mask = static_cast<std::uint32_t>(takeBytes(data, at, 4));
    if (mask >> kColumnChunkCount != 0)
        return std::nullopt;

    SavedColumn column;
    column.chunks.reserve(static_cast<std::size_t>(std::popcount(mask)));
    for (int i = 0; i < kColumnChunkCount; ++i) {
        if (!(mask & (1u << i)))
            continue;
        column.chunks.emplace_back(Int3{ chunkX, WorldMinChunkY + i, chunkZ }, VoxelChunk{});
        if (!decodeChunk(data, at, column.chunks.back().second))
            return std::nullopt;
    }
    if (data.size() - at < 4)
        return std::nullopt;
    const std::size_t activeCount = static_cast<std::size_t>(takeBytes(data, at, 4));
    if (data.size() - at != activeCount * 3)
        return std::nullopt;
    column.active.reserve(activeCount);
    for (std::size_t i = 0; i < activeCount; ++i) {
        const std::uint32_t local = static_cast<std::uint32_t>(takeBytes(data, at, 1));
        const int y = WorldMinY + static_cast<int>(takeBytes(data, at, 2));
        if (y > WorldMaxY)
            return std::nullopt;
        column.active.push_back(
            { chunkX * ChunkSize + static_cast<int>(local & 15u), y, chunkZ * ChunkSize + static_cast<int>(local >> 4) });
    }
    return column;
}

class RegionFile {
   public:
    explicit RegionFile(std::filesystem::path filePath) : path(std::move(filePath)) { openExisting(); }

    std::optional<std::string> read(std::size_t slot, bool& damaged)
    {
        damaged = false;
        if (!present || locations[slot] == 0)
            return std::nullopt;
        const std::size_t first = locations[slot] >> 8;
        const std::size_t count = locations[slot] & 0xffu;
        const auto fail = [&] {
            file.clear();
            damaged = true;
            return std::nullopt;
        };

        file.clear();
        file.seekg(static_cast<std::streamoff>(first * kSectorBytes));
        std::array<char, 4> lengthBytes{};
        file.read(lengthBytes.data(), 4);
        if (!file)
            return fail();
        std::size_t at = 0;
        const std::size_t length = static_cast<std::size_t>(takeBytes(std::string_view(lengthBytes.data(), 4), at, 4));
        if (length < kRecordOverhead - 4 || length > count * kSectorBytes - 4)
            return fail();
        std::string record(length, '\0');
        file.read(record.data(), static_cast<std::streamsize>(length));
        if (!file)
            return fail();

        const std::string_view body(record.data(), length - 4);
        std::size_t tail = length - 4;
        if (takeBytes(record, tail, 4) != crc32(body) || static_cast<std::uint8_t>(record[0]) != kStoredRaw)
            return fail();
        return std::string(body.substr(1));
    }

    void write(std::size_t slot, std::string_view payload, std::uint32_t stamp)
    {
        std::string record;
        record.reserve(payload.size() + kRecordOverhead + kSectorBytes);
        putBytes(record, payload.size() + 1 + 4, 4);
        record.push_back(static_cast<char>(kStoredRaw));
        record.append(payload);
        putBytes(record, crc32(std::string_view(record).substr(4)), 4);
        const std::size_t needed = (record.size() + kSectorBytes - 1) / kSectorBytes;
        if (needed > kMaxSectorsPerColumn)
            throw std::runtime_error("A chunk column is too large to store");
        record.resize(needed * kSectorBytes, '\0');

        if (!present)
            create();
        const std::size_t first = findFree(needed);

        file.clear();
        file.seekp(static_cast<std::streamoff>(first * kSectorBytes));
        file.write(record.data(), static_cast<std::streamsize>(record.size()));
        file.flush();
        if (!file)
            throw std::runtime_error("Unable to write " + path.string());

        const std::uint32_t entry = static_cast<std::uint32_t>((first << 8) | needed);
        std::string location;
        putBytes(location, entry, 4);
        std::string timestamp;
        putBytes(timestamp, stamp, 4);
        file.seekp(static_cast<std::streamoff>(slot * 4));
        file.write(location.data(), 4);
        file.seekp(static_cast<std::streamoff>(kSectorBytes + slot * 4));
        file.write(timestamp.data(), 4);
        file.flush();
        if (!file)
            throw std::runtime_error("Unable to update " + path.string());

        if (locations[slot] != 0)
            markUsed(locations[slot] >> 8, locations[slot] & 0xffu, false);
        markUsed(first, needed, true);
        locations[slot] = entry;
        stamps[slot] = stamp;
    }

   private:
    void openExisting()
    {
        file.open(path, std::ios::in | std::ios::out | std::ios::binary);
        if (!file)
            return;
        file.seekg(0, std::ios::end);
        const std::streamoff size = file.tellg();
        if (size < static_cast<std::streamoff>(kHeaderSectors * kSectorBytes)) {
            file.close();
            return;
        }
        std::string header(kHeaderSectors * kSectorBytes, '\0');
        file.seekg(0);
        file.read(header.data(), static_cast<std::streamsize>(header.size()));
        if (!file) {
            file.close();
            return;
        }
        present = true;

        const std::size_t sectors = (static_cast<std::size_t>(size) + kSectorBytes - 1) / kSectorBytes;
        used.assign(sectors, false);
        used[0] = used[1] = true;
        for (std::size_t slot = 0; slot < kSlotsPerRegion; ++slot) {
            std::size_t at = slot * 4;
            const std::uint32_t entry = static_cast<std::uint32_t>(takeBytes(header, at, 4));
            at = kSectorBytes + slot * 4;
            stamps[slot] = static_cast<std::uint32_t>(takeBytes(header, at, 4));
            if (entry == 0)
                continue;
            const std::size_t first = entry >> 8;
            const std::size_t count = entry & 0xffu;
            if (first < kHeaderSectors || count == 0 || first + count > sectors || overlaps(first, count)) {
                logWarning("Ignoring a damaged entry in {}", path.string());
                continue;
            }
            markUsed(first, count, true);
            locations[slot] = entry;
        }
    }

    void create()
    {
        std::error_code ignored;
        std::filesystem::create_directories(path.parent_path(), ignored);
        file.close();
        file.clear();
        file.open(path, std::ios::out | std::ios::binary | std::ios::trunc);
        const std::string header(kHeaderSectors * kSectorBytes, '\0');
        file.write(header.data(), static_cast<std::streamsize>(header.size()));
        file.flush();
        if (!file)
            throw std::runtime_error("Unable to create " + path.string());
        file.close();
        file.open(path, std::ios::in | std::ios::out | std::ios::binary);
        if (!file)
            throw std::runtime_error("Unable to open " + path.string());
        present = true;
        locations.fill(0);
        stamps.fill(0);
        used.assign(kHeaderSectors, true);
    }

    bool overlaps(std::size_t first, std::size_t count) const
    {
        for (std::size_t i = first; i < first + count; ++i)
            if (used[i])
                return true;
        return false;
    }

    void markUsed(std::size_t first, std::size_t count, bool value)
    {
        if (first + count > used.size())
            used.resize(first + count, false);
        for (std::size_t i = first; i < first + count; ++i)
            used[i] = value;
    }

    std::size_t findFree(std::size_t count) const
    {
        std::size_t run = 0;
        for (std::size_t sector = kHeaderSectors; sector < used.size(); ++sector) {
            run = used[sector] ? 0 : run + 1;
            if (run == count)
                return sector + 1 - count;
        }
        return used.size() - run;
    }

    std::filesystem::path path;
    std::fstream file;
    std::array<std::uint32_t, kSlotsPerRegion> locations{};
    std::array<std::uint32_t, kSlotsPerRegion> stamps{};
    std::vector<bool> used;
    bool present = false;
};

WorldStorage::WorldStorage(std::filesystem::path directory) : root(std::move(directory)), writer([this] { writerLoop(); }) {}

WorldStorage::~WorldStorage()
{
    {
        std::lock_guard lock(stateMutex);
        stopping = true;
    }
    wake.notify_all();
    if (writer.joinable())
        writer.join();
}

std::filesystem::path WorldStorage::regionPath(int regionX, int regionZ) const
{
    return root / kRegionFolder / ("r." + std::to_string(regionX) + "." + std::to_string(regionZ) + ".reg");
}

RegionFile& WorldStorage::region(int regionX, int regionZ)
{
    const std::uint64_t key = columnKey(regionX, regionZ);
    const auto found = regions.find(key);
    if (found != regions.end())
        return *found->second;
    if (regions.size() >= kMaxOpenRegions)
        regions.clear();
    return *regions.emplace(key, std::make_unique<RegionFile>(regionPath(regionX, regionZ))).first->second;
}

bool WorldStorage::hasLevelFiles() const
{
    std::error_code ignored;
    return std::filesystem::exists(root / kLevelName, ignored) || std::filesystem::exists(root / kLevelBackupName, ignored);
}

std::optional<LevelData> WorldStorage::readLevel() const
{
    for (const char* name : { kLevelName, kLevelBackupName }) {
        if (const std::optional<std::string> data = readWholeFile(root / name))
            if (std::optional<LevelData> level = parseLevel(*data))
                return level;
    }
    return std::nullopt;
}

void WorldStorage::writeLevel(const LevelData& level)
{
    {
        std::lock_guard lock(stateMutex);
        pendingLevel = level;
        blocked = false;
    }
    wake.notify_all();
}

std::optional<std::string> WorldStorage::readColumn(int chunkX, int chunkZ)
{
    {
        std::lock_guard lock(stateMutex);
        const auto found = pending.find(columnKey(chunkX, chunkZ));
        if (found != pending.end())
            return found->second.data;
    }
    try {
        std::lock_guard lock(ioMutex);
        bool damagedColumn = false;
        std::optional<std::string> data =
            region(floorDiv(chunkX, kRegionWidth), floorDiv(chunkZ, kRegionWidth)).read(slotOf(chunkX, chunkZ), damagedColumn);
        if (damagedColumn)
            damaged.fetch_add(1);
        return data;
    } catch (const std::exception& problem) {
        logWarning("Cannot read column ({}, {}): {}", chunkX, chunkZ, problem.what());
        return std::nullopt;
    }
}

void WorldStorage::writeColumn(int chunkX, int chunkZ, std::string data)
{
    {
        std::lock_guard lock(stateMutex);
        pending.insert_or_assign(columnKey(chunkX, chunkZ), PendingColumn{ chunkX, chunkZ, std::move(data), nextVersion++ });
        blocked = false;
    }
    wake.notify_all();
}

void WorldStorage::noteDamaged(int chunkX, int chunkZ)
{
    logWarning("Saved column ({}, {}) is unreadable", chunkX, chunkZ);
    damaged.fetch_add(1);
}

bool WorldStorage::flush()
{
    std::unique_lock lock(stateMutex);
    blocked = false;
    wake.notify_all();
    const std::uint64_t failuresAtStart = failures;
    idle.wait(lock, [&] { return (pending.empty() && !pendingLevel && !busy) || failures != failuresAtStart; });
    return pending.empty() && !pendingLevel && !busy && failures == failuresAtStart;
}

std::string WorldStorage::lastError() const
{
    std::lock_guard lock(stateMutex);
    return error;
}

std::size_t WorldStorage::pendingWrites() const
{
    std::lock_guard lock(stateMutex);
    return pending.size() + (pendingLevel ? 1 : 0);
}

void WorldStorage::writeColumnNow(const PendingColumn& column)
{
    try {
        const std::uint32_t stamp = static_cast<std::uint32_t>(
            std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
        region(floorDiv(column.x, kRegionWidth), floorDiv(column.z, kRegionWidth)).write(slotOf(column.x, column.z), column.data, stamp);
    } catch (...) {
        regions.clear();
        throw;
    }
}

void WorldStorage::writeLevelFile(const LevelData& level) const
{
    std::filesystem::create_directories(root);
    const std::filesystem::path target = root / kLevelName;
    std::filesystem::path temporary = target;
    temporary += ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        const std::string data = levelBytes(level);
        file.write(data.data(), static_cast<std::streamsize>(data.size()));
        file.close();
        if (!file)
            throw std::runtime_error("Unable to write " + temporary.string());
    }
    std::error_code failure;
    if (std::filesystem::exists(target, failure)) {
        std::filesystem::rename(target, root / kLevelBackupName, failure);
        if (failure)
            std::filesystem::remove(target, failure);
    }
    std::filesystem::rename(temporary, target);
}

void WorldStorage::writerLoop()
{
    std::unique_lock lock(stateMutex);
    for (;;) {
        wake.wait(lock, [&] { return stopping || (!blocked && (!pending.empty() || pendingLevel)); });
        if (blocked || (pending.empty() && !pendingLevel))
            break;

        busy = true;
        std::optional<LevelData> level;
        try {
            if (pendingLevel) {
                level = std::move(pendingLevel);
                pendingLevel.reset();
                lock.unlock();
                writeLevelFile(*level);
                lock.lock();
                level.reset();
            }
            if (!pending.empty()) {
                const PendingColumn job = pending.begin()->second;
                lock.unlock();
                {
                    std::lock_guard io(ioMutex);
                    writeColumnNow(job);
                }
                lock.lock();
                const auto found = pending.find(columnKey(job.x, job.z));
                if (found != pending.end() && found->second.version == job.version)
                    pending.erase(found);
            }
            if (pending.empty() && !pendingLevel)
                error.clear();
        } catch (const std::exception& problem) {
            if (!lock.owns_lock())
                lock.lock();
            if (level && !pendingLevel)
                pendingLevel = std::move(level);
            error = problem.what();
            ++failures;
            blocked = true;
        }
        busy = false;
        idle.notify_all();
    }
    busy = false;
    idle.notify_all();
}
}
