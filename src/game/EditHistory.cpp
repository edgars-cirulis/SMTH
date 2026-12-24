#include "EditHistory.hpp"

#include <utility>

namespace Game {
namespace {
using namespace Engine::Voxel;

struct Replay {
    EditHistory::Changes applied;
    bool blocked = false;
};

Replay replay(ChunkManager& world, const EditHistory::Changes& changes, bool backwards, const EditHistory::CellCheck& mayPlace)
{
    std::vector<PlacedBlock> blocks;
    for (const BlockChange& change : changes) {
        const BlockId expected = backwards ? change.after : change.before;
        const BlockId wanted = backwards ? change.before : change.after;
        if (!world.isColumnLoaded(floorDiv(change.cell.x, ChunkSize), floorDiv(change.cell.z, ChunkSize)))
            return { .blocked = true };
        const BlockId now = world.getBlock(change.cell.x, change.cell.y, change.cell.z);
        const bool untouched = now == expected || ((now == Air || isWater(now)) && (expected == Air || isWater(expected)));
        if (!untouched || now == wanted)
            continue;
        const PlacedBlock block{ change.cell, wanted };
        if (!mayPlace(block))
            return { .blocked = true };
        blocks.push_back(block);
    }
    Replay result;
    if (!blocks.empty())
        world.setBlocks(blocks, ChunkManager::LightUpdate::Now, &result.applied);
    return result;
}
}

void EditHistory::record(Changes changes)
{
    if (changes.empty())
        return;
    undone.clear();
    done.push_back(std::move(changes));
    if (done.size() > kMaxSteps)
        done.pop_front();
}

EditHistory::Changes EditHistory::undo(ChunkManager& world, const CellCheck& mayPlace)
{
    return step(done, undone, true, world, mayPlace);
}

EditHistory::Changes EditHistory::redo(ChunkManager& world, const CellCheck& mayPlace)
{
    return step(undone, done, false, world, mayPlace);
}

EditHistory::Changes EditHistory::step(Steps& from, Steps& to, bool backwards, ChunkManager& world, const CellCheck& mayPlace)
{
    while (!from.empty()) {
        Replay outcome = replay(world, from.back(), backwards, mayPlace);
        if (outcome.blocked)
            return {};
        Changes changes = std::move(from.back());
        from.pop_back();
        if (!outcome.applied.empty()) {
            to.push_back(std::move(changes));
            return std::move(outcome.applied);
        }
    }
    return {};
}
}
