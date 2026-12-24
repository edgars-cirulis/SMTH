#pragma once

#include "Items.hpp"
#include "engine/render/InterfaceCanvas.hpp"
#include "engine/render/ShaderInterface.hpp"
#include "game/BlockLight.hpp"

#include <array>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vector>

namespace Game {
struct ModelPart {
    glm::vec3 centre{ 0.0f };
    glm::vec3 size{ 1.0f };
    glm::quat turn{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::vec3 base{ 0.0f };
    std::array<Engine::Voxel::BlockTile, 6> tiles{};
    std::uint32_t tint = 0;
    std::uint32_t form = 0;
    bool iconOnly = false;
};

enum class Grip : std::uint8_t { Block, Flat, Tool, Bow };

struct ItemModel {
    std::vector<ModelPart> parts;
    glm::quat iconTurn{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::vec2 iconMiddle{ 0.0f };
    float iconSpan = 16.0f;
    Grip grip = Grip::Flat;
};

struct ItemPlacement {
    glm::vec3 centre{ 0.0f };
    glm::quat turn{ 1.0f, 0.0f, 0.0f, 0.0f };
    float size = 1.0f;
};

const ItemModel& itemModel(ItemId id);
void appendItem(std::vector<Engine::Render::AvatarInstance>& out, const ItemModel& model, const ItemPlacement& placement, BlockLight light);
void drawItemIcon(Engine::Render::InterfaceCanvas& canvas, const Engine::Render::Area& area, ItemId id, float alpha = 1.0f);

void drawFigure(Engine::Render::InterfaceCanvas& canvas,
                const Engine::Render::Area& area,
                const std::vector<Engine::Render::AvatarInstance>& parts,
                float turn,
                float tallest);

std::uint32_t packTint(std::uint32_t srgb, float amount) noexcept;
std::uint32_t packTiles(const std::array<Engine::Voxel::BlockTile, 6>& tiles, std::size_t first) noexcept;
}
