#pragma once

#include "engine/voxel/ChunkManager.hpp"

#include <deque>
#include <functional>
#include <vector>

namespace Game {
class EditHistory {
   public:
    using Changes = std::vector<Engine::Voxel::BlockChange>;
    using CellCheck = std::function<bool(const Engine::Voxel::PlacedBlock&)>;

    static constexpr std::size_t kMaxSteps = 256;

    void record(Changes changes);
    Changes undo(Engine::Voxel::ChunkManager& world, const CellCheck& mayPlace);
    Changes redo(Engine::Voxel::ChunkManager& world, const CellCheck& mayPlace);

    std::size_t undoSteps() const noexcept { return done.size(); }
    std::size_t redoSteps() const noexcept { return undone.size(); }

   private:
    using Steps = std::deque<Changes>;

    static Changes step(Steps& from, Steps& to, bool backwards, Engine::Voxel::ChunkManager& world, const CellCheck& mayPlace);

    Steps done;
    Steps undone;
};
}
