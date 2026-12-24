#pragma once

#include "ColumnBuffer.hpp"
#include "Village.hpp"

namespace Engine::Voxel {
void buildVillagePiece(ColumnBuffer& column, const VillagePiece& piece, VillageStyle style, bool plants);
}
