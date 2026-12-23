#pragma once

#include "WorldSave.hpp"
#include "WorldStorage.hpp"

#include <cstddef>
#include <cstdint>

namespace Engine::Voxel {
std::size_t importLegacyWorld(const WorldEdits& edits, std::uint32_t seed, WorldStorage& storage);
}
