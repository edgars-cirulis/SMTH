#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/WorldStorage.hpp"

#include "TempWorld.hpp"

#include <atomic>
#include <cassert>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <string>
#include <thread>
#include <vector>

using namespace Engine::Voxel;
using Engine::Voxel::Testing::TempFolder;

namespace {
std::vector<BlockId> registeredBlocks()
{
    std::vector<BlockId> ids;
    for (std::uint32_t id = 0; id <= 0xffffu; ++id)
        if (isRegisteredBlock(static_cast<BlockId>(id)))
            ids.push_back(static_cast<BlockId>(id));
    return ids;
}

VoxelChunk uniformChunk(BlockId id)
{
    std::array<BlockId, ChunkBlockCount> blocks;
    blocks.fill(id);
    VoxelChunk chunk;
    chunk.assignBlocks(blocks.data());
    return chunk;
}

VoxelChunk noisyChunk(const std::vector<BlockId>& palette, std::uint32_t seed)
{
    std::mt19937 random(seed);
    std::array<BlockId, ChunkBlockCount> blocks;
    for (BlockId& id : blocks)
        id = palette[random() % palette.size()];
    VoxelChunk chunk;
    chunk.assignBlocks(blocks.data());
    return chunk;
}

bool sameBlocks(const VoxelChunk& a, const VoxelChunk& b)
{
    return a.data() == b.data() && a.nonAirCount() == b.nonAirCount() && a.isLightProof() == b.isLightProof();
}

void testColumnCodec()
{
    const std::vector<BlockId> all = registeredBlocks();
    assert(all.size() > 50);

    const VoxelChunk air = uniformChunk(Air);
    const VoxelChunk stone = uniformChunk(Blocks::Stone);
    const VoxelChunk twoKinds = noisyChunk({ Blocks::Stone, Blocks::Dirt }, 1);
    const VoxelChunk fewKinds = noisyChunk({ Blocks::Stone, Blocks::Dirt, Blocks::Water, Air, Blocks::Sand }, 2);
    const VoxelChunk everything = noisyChunk(all, 3);

    ColumnChunks chunks{};
    chunks[0] = &stone;
    chunks[3] = &twoKinds;
    chunks[7] = &fewKinds;
    chunks[12] = &everything;
    chunks[kColumnChunkCount - 1] = &air;

    const int x = -17;
    const int z = 1'000'003;
    const std::string data = encodeColumn(x, z, chunks);
    const std::optional<SavedColumn> decoded = decodeColumn(data, x, z);
    assert(decoded && decoded->chunks.size() == 5);
    std::size_t at = 0;
    for (std::size_t i = 0; i < chunks.size(); ++i) {
        if (!chunks[i])
            continue;
        const auto& [coord, chunk] = decoded->chunks[at++];
        assert(coord == (Int3{ x, WorldMinChunkY + static_cast<int>(i), z }));
        assert(sameBlocks(chunk, *chunks[i]));
    }

    const std::vector<Int3> active{ { x * ChunkSize, WorldMinY, z * ChunkSize },
                                    { x * ChunkSize + 15, WorldMaxY, z * ChunkSize + 15 },
                                    { x * ChunkSize + 3, 70, z * ChunkSize + 9 } };
    const std::string withActive = encodeColumn(x, z, chunks, active);
    const std::optional<SavedColumn> back = decodeColumn(withActive, x, z);
    assert(back && back->active == active && back->chunks.size() == 5);
    assert(!decodeColumn(withActive.substr(0, withActive.size() - 1), x, z));
    assert(!decodeColumn(withActive + "x", x, z));

    ColumnChunks onlyUniform{};
    onlyUniform[5] = &stone;
    assert(encodeColumn(x, z, onlyUniform).size() < 40);
    assert(encodeColumn(x, z, ColumnChunks{}).size() < 20);
    const auto empty = decodeColumn(encodeColumn(x, z, ColumnChunks{}), x, z);
    assert(empty && empty->chunks.empty() && empty->active.empty());

    assert(!decodeColumn(data, x + 1, z));
    assert(!decodeColumn(data, x, z - 1));
    assert(!decodeColumn(data + "x", x, z));
    assert(!decodeColumn("", x, z));
    for (std::size_t cut = 0; cut < data.size(); cut += 97)
        assert(!decodeColumn(std::string_view(data).substr(0, cut), x, z));

    std::string badBlock = encodeColumn(x, z, onlyUniform);
    badBlock[badBlock.size() - 2] = static_cast<char>(0xff);
    badBlock[badBlock.size() - 1] = static_cast<char>(0xff);
    assert(!decodeColumn(badBlock, x, z));

    std::string badMask = encodeColumn(x, z, onlyUniform);
    badMask[12] = static_cast<char>(0x7f);
    assert(!decodeColumn(badMask, x, z));

    std::string badVersion = data;
    badVersion[0] = 99;
    assert(!decodeColumn(badVersion, x, z));
}

std::string payload(std::size_t size, char fill)
{
    return std::string(size, fill);
}

std::filesystem::path regionFile(const TempFolder& folder, int regionX, int regionZ)
{
    return folder.path() / "region" / ("r." + std::to_string(regionX) + "." + std::to_string(regionZ) + ".reg");
}

std::string readFile(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string{ std::istreambuf_iterator<char>(in), {} };
}

void writeFile(const std::filesystem::path& path, const std::string& data)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
}

void testRegionRoundTrip()
{
    TempFolder folder("csos_storage_regions");
    {
        WorldStorage storage(folder.path());
        assert(!storage.readColumn(0, 0));
        for (int z = -20; z < 20; ++z)
            for (int x = -40; x < 40; ++x)
                storage.writeColumn(
                    x, z,
                    payload(static_cast<std::size_t>(50 + ((x * 7 + z * 13) & 63) * 100), static_cast<char>('a' + (x + z + 100) % 26)));
        assert(storage.readColumn(-40, -20));
        assert(storage.flush());
        assert(storage.pendingWrites() == 0 && storage.lastError().empty());
    }
    assert(std::filesystem::exists(regionFile(folder, -2, -1)));
    assert(std::filesystem::exists(regionFile(folder, 1, 0)));
    assert(!std::filesystem::exists(regionFile(folder, 2, 0)));

    WorldStorage storage(folder.path());
    for (int z = -20; z < 20; ++z) {
        for (int x = -40; x < 40; ++x) {
            const std::optional<std::string> data = storage.readColumn(x, z);
            assert(data);
            assert(*data ==
                   payload(static_cast<std::size_t>(50 + ((x * 7 + z * 13) & 63) * 100), static_cast<char>('a' + (x + z + 100) % 26)));
        }
    }
    assert(!storage.readColumn(80, 0));
    assert(storage.damagedColumns() == 0);
}

void testRewritesReuseSectors()
{
    TempFolder folder("csos_storage_rewrites");
    WorldStorage storage(folder.path());
    for (int x = 0; x < 6; ++x)
        storage.writeColumn(x, 0, payload(3000, static_cast<char>('A' + x)));
    assert(storage.flush());
    const std::uintmax_t base = std::filesystem::file_size(regionFile(folder, 0, 0));
    assert(base == 4096u * 8);

    for (int round = 0; round < 60; ++round) {
        storage.writeColumn(round % 6, 0, payload(round % 2 ? 3000 : 6000, static_cast<char>('a' + round % 26)));
        assert(storage.flush());
    }
    assert(std::filesystem::file_size(regionFile(folder, 0, 0)) <= 4096u * 24);

    for (int x = 0; x < 6; ++x) {
        const std::optional<std::string> data = storage.readColumn(x, 0);
        assert(data && (data->size() == 3000 || data->size() == 6000));
        assert(data->find_first_not_of((*data)[0]) == std::string::npos);
    }
}

std::uint32_t slotEntry(const std::filesystem::path& file, int x, int z)
{
    const std::string header = readFile(file);
    const std::size_t slot = static_cast<std::size_t>(((z % 32) + 32) % 32 * 32 + ((x % 32) + 32) % 32);
    std::uint32_t entry = 0;
    for (int i = 0; i < 4; ++i)
        entry |= static_cast<std::uint32_t>(static_cast<unsigned char>(header[slot * 4 + static_cast<std::size_t>(i)])) << (8 * i);
    return entry;
}

void testDamagedRegions()
{
    TempFolder folder("csos_storage_damage");
    const std::filesystem::path file = regionFile(folder, 0, 0);
    {
        WorldStorage storage(folder.path());
        for (int x = 0; x < 4; ++x)
            storage.writeColumn(x, 0, payload(5000, static_cast<char>('a' + x)));
        assert(storage.flush());
    }

    {
        std::string bytes = readFile(file);
        const std::size_t first = slotEntry(file, 1, 0) >> 8;
        bytes[first * 4096 + 100] ^= 0x55;
        writeFile(file, bytes);
        WorldStorage storage(folder.path());
        assert(!storage.readColumn(1, 0));
        assert(storage.damagedColumns() == 1);
        assert(storage.readColumn(0, 0) && storage.readColumn(2, 0) && storage.readColumn(3, 0));
        storage.writeColumn(1, 0, payload(100, 'z'));
        assert(storage.flush());
        assert(storage.readColumn(1, 0) == payload(100, 'z'));
    }

    {
        int lowest = 0;
        int highest = 0;
        for (int x = 1; x < 4; ++x) {
            if (slotEntry(file, x, 0) < slotEntry(file, lowest, 0))
                lowest = x;
            if (slotEntry(file, x, 0) > slotEntry(file, highest, 0))
                highest = x;
        }
        std::string bytes = readFile(file);
        const std::size_t last = slotEntry(file, highest, 0) >> 8;
        bytes.resize(last * 4096 + 30);
        writeFile(file, bytes);
        WorldStorage storage(folder.path());
        assert(!storage.readColumn(highest, 0));
        assert(storage.readColumn(lowest, 0));
    }

    {
        int lowest = 0;
        for (int x = 1; x < 4; ++x)
            if (slotEntry(file, x, 0) < slotEntry(file, lowest, 0))
                lowest = x;
        const std::string expected = *WorldStorage(folder.path()).readColumn(lowest, 0);
        std::string bytes = readFile(file);
        const std::size_t farSlot = 5;
        bytes[farSlot * 4 + 0] = 0x01;
        bytes[farSlot * 4 + 1] = 0x00;
        bytes[farSlot * 4 + 2] = 0x7f;
        bytes[farSlot * 4 + 3] = 0x00;
        const std::size_t shared = slotEntry(file, lowest, 0) >> 8;
        const std::uint32_t overlapping = static_cast<std::uint32_t>((shared << 8) | 1u);
        for (int i = 0; i < 4; ++i)
            bytes[6 * 4 + static_cast<std::size_t>(i)] = static_cast<char>((overlapping >> (8 * i)) & 0xffu);
        writeFile(file, bytes);
        WorldStorage storage(folder.path());
        assert(!storage.readColumn(5, 0));
        assert(!storage.readColumn(6, 0));
        assert(storage.readColumn(lowest, 0) == expected);
    }

    writeFile(file, std::string(100, 'x'));
    {
        WorldStorage storage(folder.path());
        assert(!storage.readColumn(0, 0));
        storage.writeColumn(0, 0, payload(10, 'q'));
        assert(storage.flush());
        assert(storage.readColumn(0, 0) == payload(10, 'q'));
    }
    WorldStorage storage(folder.path());
    assert(storage.readColumn(0, 0) == payload(10, 'q'));
}

void testLevelFile()
{
    TempFolder folder("csos_storage_level");
    PlayerState player;
    player.x = -466.34;
    player.y = 99.49;
    player.z = 140.57;
    player.yaw = 1.25f;
    player.pitch = -0.4f;
    player.flying = true;
    player.selectedSlot = 3;
    player.hotbar = { Blocks::Grass, Blocks::Dirt, Blocks::Stone, Blocks::Brick, Blocks::Glowstone };
    player.timeOfDayHours = 15.5f;

    WorldStorage storage(folder.path());
    assert(!storage.hasLevelFiles() && !storage.readLevel());

    LevelData first;
    first.seed = 36;
    first.generatorVersion = 4;
    first.lastPlayed = 1'700'000'000;
    first.player = player;
    storage.writeLevel(first);
    assert(storage.flush());
    assert(storage.hasLevelFiles());

    const std::optional<LevelData> back = storage.readLevel();
    assert(back && back->seed == 36 && back->generatorVersion == 4 && back->lastPlayed == 1'700'000'000);
    assert(back->player && back->player->x == player.x && back->player->z == player.z && back->player->hotbar == player.hotbar);
    assert(back->player->selectedSlot == 3 && back->player->flying && back->player->timeOfDayHours == 15.5f);

    LevelData second = first;
    second.lastPlayed = 1'800'000'000;
    second.player.reset();
    storage.writeLevel(second);
    assert(storage.flush());
    assert(storage.readLevel()->lastPlayed == 1'800'000'000 && !storage.readLevel()->player);
    assert(std::filesystem::exists(folder.path() / "level.dat_old"));

    std::string bytes = readFile(folder.path() / "level.dat");
    bytes[bytes.size() / 2] ^= 0x10;
    writeFile(folder.path() / "level.dat", bytes);
    const std::optional<LevelData> fallback = storage.readLevel();
    assert(fallback && fallback->lastPlayed == 1'700'000'000);

    writeFile(folder.path() / "level.dat_old", "junk");
    assert(storage.hasLevelFiles() && !storage.readLevel());

    std::filesystem::remove(folder.path() / "level.dat");
    std::filesystem::remove(folder.path() / "level.dat_old");
    LevelData damagedPlayer = first;
    damagedPlayer.player->y = 9000.0;
    storage.writeLevel(damagedPlayer);
    assert(storage.flush());
    const std::optional<LevelData> noPlayer = storage.readLevel();
    assert(noPlayer && noPlayer->seed == 36 && !noPlayer->player);
}

void testFailedWritesAreReportedAndRetried()
{
    TempFolder folder("csos_storage_failure");
    std::filesystem::create_directories(folder.path());
    writeFile(folder.path() / "region", "this is a file where a folder should be");

    WorldStorage storage(folder.path());
    storage.writeColumn(3, 4, payload(500, 'k'));
    assert(!storage.flush());
    assert(!storage.lastError().empty());
    assert(storage.pendingWrites() == 1);
    assert(storage.readColumn(3, 4) == payload(500, 'k'));
    assert(!storage.flush());

    std::filesystem::remove(folder.path() / "region");
    assert(storage.flush());
    assert(storage.lastError().empty() && storage.pendingWrites() == 0);
    assert(storage.readColumn(3, 4) == payload(500, 'k'));

    WorldStorage reopened(folder.path());
    assert(reopened.readColumn(3, 4) == payload(500, 'k'));
}

void testReadersSeeConsistentData()
{
    TempFolder folder("csos_storage_threads");
    WorldStorage storage(folder.path());
    constexpr int kColumns = 64;
    for (int x = 0; x < kColumns; ++x)
        storage.writeColumn(x, x % 3, payload(2000, 'a'));
    assert(storage.flush());

    std::atomic<bool> stop{ false };
    std::atomic<int> reads{ 0 };
    std::vector<std::thread> readers;
    for (int t = 0; t < 3; ++t) {
        readers.emplace_back([&, t] {
            std::mt19937 random(static_cast<std::uint32_t>(t));
            while (!stop.load()) {
                const int x = static_cast<int>(random() % kColumns);
                const std::optional<std::string> data = storage.readColumn(x, x % 3);
                assert(data && !data->empty());
                assert(data->find_first_not_of((*data)[0]) == std::string::npos);
                reads.fetch_add(1);
            }
        });
    }
    for (int round = 0; round < 40; ++round) {
        for (int x = 0; x < kColumns; ++x)
            storage.writeColumn(
                x, x % 3, payload(static_cast<std::size_t>(1000 + (round * 37 + x * 11) % 5000), static_cast<char>('a' + round % 26)));
        if (round % 4 == 0)
            assert(storage.flush());
    }
    assert(storage.flush());
    stop = true;
    for (std::thread& reader : readers)
        reader.join();
    assert(reads.load() > 0);
}
}

int main()
{
    testColumnCodec();
    testRegionRoundTrip();
    testRewritesReuseSectors();
    testDamagedRegions();
    testLevelFile();
    testFailedWritesAreReportedAndRetried();
    testReadersSeeConsistentData();
    std::cout << "World storage smoke passed\n";
    return 0;
}
