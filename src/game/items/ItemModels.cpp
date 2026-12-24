#include "ItemModels.hpp"

#include "engine/voxel/BlockShapes.hpp"
#include "engine/voxel/Materials.hpp"
#include "engine/voxel/PlantSprites.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <unordered_map>

namespace Game {
namespace {
using Engine::Render::Point;
using Engine::Voxel::BlockTile;
constexpr float kDegrees = std::numbers::pi_v<float> / 180.0f;
constexpr float kIconFill = 0.94f;

glm::quat about(const glm::vec3& axis, float degrees)
{
    return glm::angleAxis(degrees * kDegrees, axis);
}
constexpr glm::vec3 kX{ 1.0f, 0.0f, 0.0f };
constexpr glm::vec3 kY{ 0.0f, 1.0f, 0.0f };
constexpr glm::vec3 kZ{ 0.0f, 0.0f, 1.0f };

class Builder {
   public:
    explicit Builder(const ItemDefinition& item) : item(item) {}

    ModelPart& box(glm::vec3 centre, glm::vec3 size, float roll = 0.0f) { return box(centre, size, item.surface, 0, roll); }
    ModelPart& box(glm::vec3 centre, glm::vec3 size, BlockTile tile, std::uint32_t tint, float roll = 0.0f)
    {
        ModelPart part;
        part.centre = centre;
        part.size = size;
        part.turn = about(kZ, roll);
        part.tiles.fill(tile);
        part.tint = tint;
        part.base = glm::vec3(static_cast<float>(model.parts.size()) * 0.37f, 0.21f, 0.43f);
        model.parts.push_back(part);
        return model.parts.back();
    }
    ModelPart& shade(glm::vec3 centre, glm::vec3 size, std::uint32_t color, float roll = 0.0f, float amount = 0.7f)
    {
        return box(centre, size, item.surface, packTint(color, amount), roll);
    }
    ModelPart& wood(glm::vec3 centre, glm::vec3 size, float roll = 0.0f)
    {
        return box(centre, size, BlockTile::OakPlanks, packTint(0x5e4226, 0.55f), roll);
    }

    const ItemDefinition& item;
    ItemModel model;
};

void turned(ModelPart& part, const glm::quat& extra)
{
    part.turn = part.turn * extra;
}

void buildTool(Builder& b)
{
    const std::uint32_t edge = packTint(b.item.colors.light, 0.35f);
    b.model.grip = Grip::Tool;
    b.model.iconTurn = about(kZ, -45.0f) * about(kY, -14.0f);
    switch (b.item.look) {
        case ItemLook::Pickaxe:
            b.wood({ 0, -1, 0 }, { 1.3f, 14, 1.3f });
            b.box({ 0, 6.2f, 0 }, { 3.6f, 2.3f, 2.0f });
            for (const float side : { -1.0f, 1.0f }) {
                b.box({ side * 3.3f, 5.7f, 0 }, { 3.9f, 1.8f, 1.5f }, side * -17.0f);
                b.box({ side * 6.3f, 4.2f, 0 }, { 3.6f, 1.2f, 1.1f }, b.item.surface, edge, side * -36.0f);
            }
            break;
        case ItemLook::Axe:
            b.wood({ 0, -1, 0 }, { 1.3f, 14, 1.3f });
            b.box({ 0.6f, 4.6f, 0 }, { 3.2f, 3.4f, 2.0f });
            b.box({ 3.6f, 4.4f, 0 }, { 3.4f, 5.0f, 1.2f });
            b.box({ 5.5f, 4.2f, 0 }, { 1.1f, 6.6f, 0.7f }, b.item.surface, edge);
            break;
        case ItemLook::Shovel:
            b.wood({ 0, -2.4f, 0 }, { 1.2f, 11.4f, 1.2f });
            b.wood({ 0, -8.2f, 0 }, { 3.0f, 1.2f, 1.3f });
            b.box({ 0, 4.6f, 0 }, { 2.0f, 2.6f, 1.6f });
            b.box({ 0, 6.0f, 0 }, { 4.6f, 4.2f, 0.9f });
            b.box({ 0, 8.6f, 0 }, { 3.2f, 1.4f, 0.8f }, b.item.surface, edge);
            break;
        case ItemLook::Sword:
            b.wood({ 0, -6.6f, 0 }, { 1.2f, 3.8f, 1.2f });
            b.box({ 0, -8.8f, 0 }, { 1.8f, 1.2f, 1.6f });
            b.box({ 0, -4.4f, 0 }, { 5.6f, 1.1f, 1.7f });
            b.box({ 0, 1.8f, 0 }, { 2.1f, 11.6f, 0.7f });
            b.box({ 0, 1.6f, 0 }, { 0.6f, 10.4f, 0.95f }, b.item.surface, packTint(b.item.colors.dark, 0.45f));
            b.box({ 0, 7.6f, 0 }, { 1.48f, 1.48f, 0.68f }, b.item.surface, edge, 45.0f);
            break;
        case ItemLook::Dagger:
            b.wood({ 0, -6.6f, 0 }, { 1.2f, 3.4f, 1.2f });
            b.box({ 0, -8.6f, 0 }, { 1.6f, 1.0f, 1.4f });
            b.box({ 0, -4.5f, 0 }, { 3.6f, 0.9f, 1.5f });
            b.box({ 0, -1.2f, 0 }, { 1.8f, 6.0f, 0.6f });
            b.box({ 0, -1.4f, 0 }, { 0.5f, 5.0f, 0.85f }, b.item.surface, packTint(b.item.colors.dark, 0.45f));
            b.box({ 0, 1.8f, 0 }, { 1.27f, 1.27f, 0.58f }, b.item.surface, edge, 45.0f);
            break;
        case ItemLook::Greatsword:
            b.box({ 0, -9.6f, 0 }, { 1.4f, 7.2f, 1.4f }, BlockTile::Leather, 0);
            b.box({ 0, -13.6f, 0 }, { 2.2f, 1.5f, 2.0f });
            b.box({ 0, -5.6f, 0 }, { 8.2f, 1.3f, 2.0f });
            for (const float side : { -1.0f, 1.0f })
                b.box({ side * 3.9f, -4.9f, 0 }, { 1.2f, 2.2f, 1.8f }, side * 18.0f);
            b.box({ 0, 3.4f, 0 }, { 3.2f, 17.0f, 0.9f });
            b.box({ 0, 2.6f, 0 }, { 0.9f, 15.0f, 1.2f }, b.item.surface, packTint(b.item.colors.dark, 0.45f));
            b.box({ 0, 11.9f, 0 }, { 2.26f, 2.26f, 0.86f }, b.item.surface, edge, 45.0f);
            break;
        case ItemLook::Staff:
            b.wood({ 0, -3.0f, 0 }, { 1.4f, 21.0f, 1.4f });
            b.box({ 0, -13.0f, 0 }, { 1.9f, 1.3f, 1.9f }, BlockTile::GoldBlock, 0);
            b.box({ 0, 7.2f, 0 }, { 2.4f, 1.2f, 2.4f }, BlockTile::GoldBlock, 0);
            for (const float side : { -1.0f, 1.0f }) {
                b.box({ side * 2.1f, 9.4f, 0 }, { 0.8f, 4.2f, 0.9f }, BlockTile::GoldBlock, 0, side * -16.0f);
                b.box({ side * 1.9f, 12.4f, 0 }, { 0.7f, 2.6f, 0.8f }, BlockTile::GoldBlock, 0, side * 24.0f);
            }
            turned(b.box({ 0, 10.8f, 0 }, { 2.2f, 4.6f, 2.2f }), about(kY, 45.0f));
            break;
        default:
            b.wood({ 0, -1, 0 }, { 1.3f, 14, 1.3f });
            b.box({ 1.4f, 5.8f, 0 }, { 5.0f, 1.5f, 1.6f });
            b.box({ 4.4f, 4.9f, 0 }, { 1.4f, 3.0f, 1.7f }, b.item.surface, edge, 14.0f);
            break;
    }
}

void buildShield(Builder& b)
{
    const std::uint32_t rim = packTint(b.item.colors.dark, 0.5f);
    const std::uint32_t shine = packTint(b.item.colors.light, 0.4f);
    b.model.grip = Grip::Flat;
    b.model.iconTurn = about(kX, 8.0f) * about(kY, 158.0f);
    for (int plank = -1; plank <= 1; ++plank) {
        const auto side = static_cast<float>(plank);
        b.box({ side * 3.7f, plank == 0 ? -0.4f : 0.6f, 0.25f * std::abs(side) }, { 3.6f, plank == 0 ? 14.6f : 12.0f, 1.1f },
              b.item.surface, packTint(plank == 0 ? b.item.colors.middle : b.item.colors.dark, 0.35f));
    }
    b.box({ 0, 7.2f, 0 }, { 11.6f, 1.1f, 1.7f }, BlockTile::ForgedSteel, rim);
    for (const float side : { -1.0f, 1.0f }) {
        b.box({ side * 5.6f, 1.4f, 0.2f }, { 1.0f, 11.6f, 1.7f }, BlockTile::ForgedSteel, rim);
        b.box({ side * 2.9f, -6.6f, 0.1f }, { 7.4f, 1.0f, 1.6f }, BlockTile::ForgedSteel, rim, side * 24.0f);
    }
    b.box({ 0, 0.8f, -0.9f }, { 4.4f, 4.4f, 1.0f }, BlockTile::ForgedSteel, 0);
    turned(b.box({ 0, 0.8f, -1.5f }, { 2.4f, 2.4f, 1.4f }, BlockTile::ForgedSteel, shine), about(kZ, 45.0f));
    b.box({ 0, 0.8f, 1.0f }, { 1.6f, 6.4f, 0.8f }, BlockTile::Leather, 0);
}

void buildBow(Builder& b)
{
    b.model.grip = Grip::Bow;
    b.model.iconTurn = about(kZ, -45.0f) * about(kY, -12.0f);
    b.box({ 3.2f, 0, 0 }, { 1.5f, 4.4f, 1.6f }, BlockTile::Leather, 0);
    for (const float side : { -1.0f, 1.0f }) {
        b.box({ 2.6f, side * 3.9f, 0 }, { 1.3f, 4.2f, 1.3f }, b.item.surface, 0, side * 16.0f);
        b.box({ 0.7f, side * 7.0f, 0 }, { 1.1f, 3.6f, 1.1f }, b.item.surface, 0, side * 44.0f);
    }
    b.box({ -0.6f, 0, 0 }, { 0.22f, 16.2f, 0.22f }, BlockTile::WoolWhite, 0);
}

void buildArrow(Builder& b)
{
    b.model.iconTurn = about(kZ, -45.0f) * about(kY, -20.0f);
    b.wood({ 0, 0, 0 }, { 0.7f, 13, 0.7f });
    b.box({ 0, 7.0f, 0 }, { 1.5f, 1.5f, 0.6f }, BlockTile::Deepslate, 0, 45.0f);
    b.box({ 0, -5.4f, 0 }, { 2.8f, 2.6f, 0.3f }, BlockTile::WoolWhite, 0);
    b.box({ 0, -5.4f, 0 }, { 0.3f, 2.6f, 2.8f }, BlockTile::WoolWhite, 0);
}

void buildFood(Builder& b)
{
    const ItemColors& c = b.item.colors;
    b.model.iconTurn = about(kX, 24.0f) * about(kY, -32.0f);
    switch (b.item.look) {
        case ItemLook::Loaf:
            b.shade({ 0, -0.6f, 0 }, { 12, 4.2f, 5.6f }, c.middle);
            b.shade({ 0, 1.9f, 0 }, { 10.6f, 1.2f, 4.4f }, c.dark);
            for (const float x : { -3.0f, 0.0f, 3.0f })
                turned(b.shade({ x, 2.45f, 0 }, { 0.9f, 0.5f, 3.6f }, c.light, 0.0f, 0.85f), about(kY, 24.0f));
            break;
        case ItemLook::Apple:
            b.box({ 0, -0.4f, 0 }, { 8.4f, 7.0f, 8.4f });
            b.box({ 0, -0.6f, 0 }, { 9.2f, 4.6f, 7.0f });
            b.box({ 0, -0.6f, 0 }, { 7.0f, 4.6f, 9.2f });
            b.box({ 0, 3.4f, 0 }, { 5.4f, 1.0f, 5.4f }, b.item.surface, packTint(c.light, 0.3f));
            b.wood({ 0.3f, 4.9f, 0 }, { 0.8f, 2.4f, 0.8f }, -10.0f);
            turned(b.box({ 2.0f, 5.3f, 0 }, { 3.2f, 0.5f, 1.9f }, BlockTile::Moss, packTint(0x4c8a2c, 0.5f), 18.0f), about(kY, 20.0f));
            break;
        case ItemLook::Berries: {
            constexpr std::array<glm::vec3, 6> spots{
                { { -2.4f, -1.8f, 1 }, { 1.8f, -2.4f, 1.4f }, { 0, 1, 2 }, { -1.6f, 1.2f, -2 }, { 2.6f, 1.4f, -1.2f }, { 0.2f, -2, -2.6f } }
            };
            for (std::size_t i = 0; i < spots.size(); ++i)
                turned(b.box(spots[i], glm::vec3(3.5f), b.item.surface, packTint(i % 2 ? c.middle : c.dark, 0.45f), 12.0f * float(i)),
                       about(kY, 25.0f * float(i)));
            b.wood({ 0, 4.0f, 0 }, { 0.7f, 3.2f, 0.7f }, 8.0f);
            b.box({ 2.2f, 4.4f, 0 }, { 3.8f, 0.5f, 2.6f }, BlockTile::Moss, packTint(0x4c8a2c, 0.5f), 14.0f);
            break;
        }
        case ItemLook::Drumstick:
            b.box({ 1.2f, 1.2f, 0 }, { 6.4f, 6.0f, 5.6f }, b.item.surface, packTint(c.middle, 0.45f), 40.0f);
            b.box({ -1.8f, -1.8f, 0 }, { 4.6f, 4.2f, 4.0f }, b.item.surface, packTint(c.middle, 0.45f), 40.0f);
            b.box({ -4.8f, -4.8f, 0 }, { 1.4f, 5.4f, 1.4f }, BlockTile::Bone, 0, -45.0f);
            b.box({ -6.5f, -6.5f, 0 }, { 2.8f, 1.8f, 1.8f }, BlockTile::Bone, 0, -45.0f);
            break;
        default:
            b.box({ 0, 0, 0 }, { 10.6f, 6.4f, 2.6f }, b.item.surface, packTint(c.middle, 0.35f), -14.0f);
            b.box({ -1.4f, 2.2f, 0 }, { 7.2f, 4.4f, 2.4f }, b.item.surface, packTint(c.middle, 0.35f), -14.0f);
            b.box({ 0.9f, 3.9f, 0 }, { 8.4f, 1.0f, 2.8f }, b.item.surface, packTint(c.light, 0.75f), -14.0f);
            b.box({ -2.6f, 0.4f, 0 }, { 2.4f, 2.0f, 3.0f }, BlockTile::Bone, 0, -14.0f);
            break;
    }
}

void buildMaterial(Builder& b)
{
    const ItemColors& c = b.item.colors;
    b.model.iconTurn = about(kX, 26.0f) * about(kY, -34.0f);
    switch (b.item.look) {
        case ItemLook::Rod:
            b.model.iconTurn = about(kZ, -45.0f) * about(kY, -18.0f);
            b.wood({ 0, 0, 0 }, { 1.4f, 13.4f, 1.4f });
            b.wood({ 0.9f, 2.6f, 0 }, { 0.9f, 2.4f, 0.9f }, -38.0f);
            break;
        case ItemLook::Lump:
            turned(b.shade({ 0, -0.6f, 0 }, { 7.6f, 5.8f, 6.8f }, c.middle, 10.0f, 0.55f), about(kY, 18.0f));
            turned(b.shade({ -2.4f, 1.8f, 1.0f }, { 4.6f, 4.0f, 4.4f }, c.dark, -22.0f, 0.6f), about(kX, 24.0f));
            turned(b.shade({ 2.6f, 1.4f, -0.8f }, { 4.4f, 4.6f, 4.8f }, c.light, 28.0f, 0.4f), about(kX, -18.0f));
            break;
        case ItemLook::Ingot:
            b.shade({ 0, -1.2f, 0 }, { 11.6f, 2.0f, 5.6f }, c.dark, 0.0f, 0.3f);
            b.shade({ 0, 0.4f, 0 }, { 10.4f, 1.6f, 4.6f }, c.middle, 0.0f, 0.3f);
            b.shade({ 0, 1.4f, 0 }, { 9.4f, 0.6f, 3.7f }, c.light, 0.0f, 0.35f);
            break;
        case ItemLook::Gem:
            turned(b.shade({ 0, 0, 0 }, { 6.4f, 6.4f, 6.4f }, c.middle, 45.0f, 0.4f), about(kX, 35.26f));
            turned(b.shade({ 3.6f, -2.8f, 1.6f }, { 3.2f, 3.2f, 3.2f }, c.light, 35.0f, 0.4f), about(kX, 25.0f));
            break;
        case ItemLook::Dust:
            b.shade({ 0, -2.2f, 0 }, { 10.4f, 1.2f, 8.4f }, c.dark, 0.0f, 0.5f);
            b.shade({ -0.4f, -1.0f, 0.2f }, { 7.4f, 1.5f, 5.8f }, c.middle, 0.0f, 0.5f);
            b.shade({ 0.2f, 0.3f, 0 }, { 4.2f, 1.4f, 3.2f }, c.light, 0.0f, 0.4f);
            break;
        case ItemLook::Bone:
            b.model.iconTurn = about(kZ, -45.0f) * about(kY, -18.0f);
            b.box({ 0, 0, 0 }, { 1.8f, 9.6f, 1.8f });
            for (const float end : { -1.0f, 1.0f })
                for (const float side : { -1.0f, 1.0f })
                    b.box({ side * 1.2f, end * 5.4f, 0 }, { 2.3f, 2.5f, 2.1f }, side * end * -14.0f);
            break;
        case ItemLook::Thread:
            for (int i = 0; i < 5; ++i)
                turned(b.box({ 0, -2.8f + 1.4f * float(i), 0 }, { 7.6f, 1.1f, 7.6f }, 6.0f * float(i % 2 ? 1 : -1)),
                       about(kY, 31.0f * float(i)));
            b.box({ 4.6f, 2.0f, 2.8f }, { 0.5f, 6.0f, 0.5f }, 28.0f);
            break;
        case ItemLook::Feather:
            b.model.iconTurn = about(kZ, -42.0f) * about(kY, -14.0f);
            b.box({ 0, -0.6f, 0 }, { 0.6f, 14.4f, 0.6f }, b.item.surface, packTint(c.dark, 0.5f));
            b.box({ 0, 1.8f, 0 }, { 4.0f, 8.0f, 0.35f });
            b.box({ 0.2f, 6.0f, 0 }, { 2.6f, 3.0f, 0.35f }, 20.0f);
            break;
        case ItemLook::Hide:
            b.model.iconTurn = about(kX, 18.0f) * about(kY, -22.0f);
            b.box({ 0, 0, 0 }, { 8.4f, 10.0f, 0.9f });
            b.box({ 0, 3.0f, 0 }, { 12.0f, 2.6f, 0.8f }, 4.0f);
            b.box({ 0, -3.8f, 0 }, { 11.0f, 2.4f, 0.8f }, -5.0f);
            b.shade({ 0, 0.4f, 0.15f }, { 6.0f, 7.4f, 0.8f }, c.light, 0.0f, 0.35f);
            break;
        case ItemLook::Grain:
            b.model.iconTurn = about(kZ, -24.0f) * about(kY, -20.0f);
            for (const float lean : { -16.0f, 0.0f, 16.0f }) {
                const float s = std::sin(-lean * kDegrees);
                const float k = std::cos(lean * kDegrees);
                b.shade({ -s * 2.0f, -2.4f * k, lean * 0.04f }, { 0.6f, 9.6f, 0.6f }, c.middle, lean);
                b.shade({ s * 4.6f, 4.6f * k, lean * 0.04f }, { 1.9f, 5.2f, 1.9f }, c.light, lean, 0.6f);
            }
            b.shade({ 0, -3.4f, 0 }, { 3.0f, 1.0f, 2.2f }, c.dark);
            break;
        case ItemLook::Seeds: {
            constexpr std::array<glm::vec3, 7> spots{ { { -3.4f, -1.6f, 1 },
                                                        { 0, -2.2f, 2 },
                                                        { 3.4f, -1.2f, 0.4f },
                                                        { -1.6f, 1.2f, -1 },
                                                        { 2, 1.8f, -1.4f },
                                                        { 0.2f, 4, 0 },
                                                        { -4.2f, 2.6f, -1.4f } } };
            for (std::size_t i = 0; i < spots.size(); ++i)
                turned(b.shade(spots[i], { 2.4f, 1.5f, 1.5f }, i % 3 ? c.middle : c.light, 37.0f * float(i)), about(kY, 29.0f * float(i)));
            break;
        }
        case ItemLook::Crystal:
            b.shade({ 0, 0.6f, 0 }, { 3.0f, 11.0f, 3.0f }, c.middle, 0.0f, 0.4f);
            turned(b.shade({ 0, 6.4f, 0 }, { 2.1f, 2.1f, 2.1f }, c.light, 45.0f, 0.4f), about(kY, 45.0f));
            b.shade({ 2.9f, -1.6f, 0.6f }, { 2.3f, 7.0f, 2.3f }, c.dark, -22.0f, 0.4f);
            b.shade({ -2.8f, -1.8f, -0.4f }, { 2.2f, 6.2f, 2.2f }, c.light, 20.0f, 0.35f);
            break;
        case ItemLook::Heart:
            turned(b.box({ 0, 0, 0 }, { 7.6f, 7.6f, 7.6f }, 45.0f), about(kX, 35.26f));
            turned(b.box({ 0, 0, 0 }, { 8.6f, 2.0f, 8.6f }, BlockTile::EyeCold, 0, 0.0f), about(kY, 45.0f));
            turned(b.box({ 0, 0, 0 }, { 2.0f, 9.4f, 2.0f }, BlockTile::EyeCold, 0, 0.0f), about(kY, 45.0f));
            break;
        case ItemLook::Helmet:
            b.box({ 0, 2.6f, 0 }, { 10, 4.4f, 9.4f });
            b.box({ 0, 5.0f, 0 }, { 8.2f, 1.2f, 7.6f }, b.item.surface, packTint(c.light, 0.3f));
            for (const float side : { -1.0f, 1.0f })
                b.box({ side * 4.4f, -1.6f, -0.4f }, { 1.4f, 4.6f, 8.4f });
            b.box({ 0, -1.4f, -4.2f }, { 8.6f, 4.6f, 1.2f });
            b.box({ 0, -0.2f, 4.4f }, { 1.4f, 3.0f, 1.0f }, b.item.surface, packTint(c.dark, 0.35f));
            break;
        case ItemLook::Chestplate:
            b.box({ 0, -0.8f, 0 }, { 9, 9.6f, 5.2f });
            b.box({ 0, 1.0f, 2.7f }, { 7.0f, 4.6f, 0.8f }, b.item.surface, packTint(c.light, 0.3f));
            for (const float side : { -1.0f, 1.0f }) {
                b.box({ side * 5.6f, 2.2f, 0 }, { 3.0f, 4.4f, 5.6f }, side * -10.0f);
                b.box({ side * 3.0f, 4.6f, 0 }, { 2.4f, 1.6f, 4.8f });
            }
            b.box({ 0, -4.8f, 0 }, { 9.4f, 1.2f, 5.6f }, b.item.surface, packTint(c.dark, 0.35f));
            break;
        case ItemLook::Leggings:
            b.box({ 0, 4.2f, 0 }, { 9.4f, 3.0f, 5.2f });
            for (const float side : { -1.0f, 1.0f }) {
                b.box({ side * 2.6f, -1.6f, 0 }, { 3.9f, 9.4f, 4.8f });
                b.box({ side * 2.6f, -0.6f, 2.5f }, { 2.9f, 2.4f, 0.8f }, b.item.surface, packTint(c.light, 0.3f));
            }
            break;
        case ItemLook::Boots:
            for (const float side : { -1.0f, 1.0f }) {
                b.box({ side * 3.2f, 0.6f, -1.0f }, { 4.2f, 6.6f, 4.4f });
                b.box({ side * 3.2f, -2.2f, 1.6f }, { 4.3f, 2.8f, 7.6f });
                b.box({ side * 3.2f, 3.6f, -1.0f }, { 4.7f, 1.2f, 4.9f }, b.item.surface, packTint(c.light, 0.35f));
            }
            break;
        default:
            b.box({ 0, 0, 0 }, { 8, 8, 8 });
            break;
    }
}

Engine::Voxel::BlockId shownState(Engine::Voxel::BlockId id)
{
    const Engine::Voxel::BlockDefinition& block = Engine::Voxel::blockDefinition(id);
    if (block.faced)
        return static_cast<Engine::Voxel::BlockId>(id + Engine::Voxel::South);
    if (block.shape == Engine::Voxel::BlockShape::Stairs)
        return static_cast<Engine::Voxel::BlockId>(id + Engine::Voxel::East);
    return id;
}

bool isFlatBlock(Engine::Voxel::BlockShape shape)
{
    using Engine::Voxel::BlockShape;
    return shape == BlockShape::Door || shape == BlockShape::Ladder || shape == BlockShape::Pane || shape == BlockShape::Sign ||
           shape == BlockShape::Banner;
}

void addBlockParts(ItemModel& model, Engine::Voxel::BlockId id, glm::vec3 shift)
{
    using namespace Engine::Voxel;
    const BlockDefinition& block = blockDefinition(id);
    for (const Box& box : shapeBoxes(id, BoxKind::Visual)) {
        const glm::vec3 low(box.x0, box.y0, box.z0);
        const glm::vec3 high(box.x1, box.y1, box.z1);
        ModelPart part;
        part.centre = 0.5f * (low + high) - 8.0f + shift;
        part.size = high - low;
        part.base = low / 16.0f;
        for (int axis = 0; axis < 3; ++axis)
            for (int side = 0; side < 2; ++side)
                part.tiles[static_cast<std::size_t>(axis * 2 + side)] = faceTile(block, axis, side == 0 ? -1 : 1);
        model.parts.push_back(part);
    }
}

std::uint32_t srgbOf(Engine::Voxel::Rgb color)
{
    const auto byte = [](float value) { return static_cast<std::uint32_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)); };
    return byte(color.r) << 16 | byte(color.g) << 8 | byte(color.b);
}

void addSprite(ItemModel& model, BlockTile tile)
{
    using namespace Engine::Voxel;
    const PlantSprite& sprite = plantSprite(tile);
    for (int y = 0; y < kSpriteSize; ++y) {
        for (int x = 0; x < kSpriteSize;) {
            const std::uint8_t value = sprite.at(x, y);
            int end = x + 1;
            while (value != 0 && end < kSpriteSize && sprite.at(end, y) == value)
                ++end;
            if (value != 0) {
                ModelPart part;
                part.centre = { 0.5f * static_cast<float>(x + end) - 8.0f, static_cast<float>(y) - 7.5f, 0.0f };
                part.size = { static_cast<float>(end - x), 1.0f, 0.7f };
                part.tiles.fill(BlockTile::WoolWhite);
                part.tint = packTint(srgbOf(plantIconColor(tile, value)), 0.92f);
                model.parts.push_back(part);
            }
            x = end;
        }
    }
}

ItemModel blockModel(Engine::Voxel::BlockId id)
{
    using namespace Engine::Voxel;
    ItemModel model;
    const BlockDefinition& block = blockDefinition(id);
    if (block.plant) {
        addSprite(model, block.top);
        return model;
    }
    if (isWater(id)) {
        ModelPart water;
        water.size = { 16.0f, 14.0f, 16.0f };
        water.tiles.fill(block.top);
        water.tint = packTint(0x3a78c8, 0.7f);
        model.parts.push_back(water);
        model.iconTurn = about(kX, 30.0f) * about(kY, -45.0f);
        model.grip = Grip::Block;
        return model;
    }
    if (block.shape == BlockShape::Bed) {
        const glm::vec3 toHead(8.0f * static_cast<float>(kFacingX[North]), 0.0f, 8.0f * static_cast<float>(kFacingZ[North]));
        addBlockParts(model, id, -toHead);
        addBlockParts(model, static_cast<BlockId>(id + 4), toHead);
        model.iconTurn = about(kX, 30.0f) * about(kY, 40.0f);
        model.grip = Grip::Block;
        return model;
    }
    const bool flat = isFlatBlock(block.shape);
    addBlockParts(model, shownState(id), {});
    model.grip = Grip::Block;
    model.iconTurn = flat ? about(kX, 12.0f) * about(kY, 28.0f) : about(kX, 30.0f) * about(kY, -45.0f);
    if (block.shape == BlockShape::Torch) {
        model.iconTurn = about(kZ, -24.0f) * about(kX, 22.0f) * about(kY, -45.0f);
        ModelPart flame;
        flame.centre = model.parts.front().centre + glm::vec3(0.0f, 0.5f * model.parts.front().size.y + 0.9f, 0.0f);
        flame.size = glm::vec3(2.5f, 2.6f, 2.5f);
        flame.tiles.fill(BlockTile::Glowstone);
        flame.tint = packTint(0xffb03a, 0.55f);
        flame.iconOnly = true;
        model.parts.push_back(flame);
    }
    return model;
}

void fitIcon(ItemModel& model)
{
    glm::vec2 low(1.0e9f);
    glm::vec2 high(-1.0e9f);
    for (const ModelPart& part : model.parts) {
        for (int corner = 0; corner < 8; ++corner) {
            const glm::vec3 half = 0.5f * part.size * glm::vec3(corner & 1 ? 1 : -1, corner & 2 ? 1 : -1, corner & 4 ? 1 : -1);
            const glm::vec3 seen = model.iconTurn * (part.centre + part.turn * half);
            low = glm::min(low, glm::vec2(seen));
            high = glm::max(high, glm::vec2(seen));
        }
    }
    model.iconMiddle = 0.5f * (low + high);
    model.iconSpan = std::max({ high.x - low.x, high.y - low.y, 7.0f });
}

ItemModel makeModel(ItemId id)
{
    ItemModel model;
    if (isBlockItem(id)) {
        model = blockModel(id);
    } else {
        Builder builder(itemDefinition(id));
        switch (builder.item.look) {
            case ItemLook::Pickaxe:
            case ItemLook::Axe:
            case ItemLook::Shovel:
            case ItemLook::Sword:
            case ItemLook::Hoe:
            case ItemLook::Dagger:
            case ItemLook::Greatsword:
            case ItemLook::Staff:
                buildTool(builder);
                break;
            case ItemLook::Shield:
                buildShield(builder);
                break;
            case ItemLook::Bow:
                buildBow(builder);
                break;
            case ItemLook::Arrow:
                buildArrow(builder);
                break;
            case ItemLook::Loaf:
            case ItemLook::Apple:
            case ItemLook::Berries:
            case ItemLook::Meat:
            case ItemLook::Drumstick:
                buildFood(builder);
                break;
            default:
                buildMaterial(builder);
                break;
        }
        model = std::move(builder.model);
    }
    fitIcon(model);
    return model;
}

struct IconFace {
    std::array<Point, 4> corners;
    std::array<Point, 4> coordinates;
    float depth = 0.0f;
    float shade = 1.0f;
    std::uint32_t layer = 0;
    std::uint32_t tint = 0;
};

void addFaces(std::vector<IconFace>& faces, const ItemModel& model, const ModelPart& part, float scale, float x, float y)
{
    const glm::quat turn = model.iconTurn * part.turn;
    const glm::vec3 centre = model.iconTurn * part.centre - glm::vec3(model.iconMiddle, 0.0f);
    for (int face = 0; face < 6; ++face) {
        const int axis = face >> 1;
        const float side = face & 1 ? 1.0f : -1.0f;
        glm::vec3 normal(0.0f);
        normal[axis] = side;
        const glm::vec3 seen = turn * normal;
        if (seen.z <= 0.01f)
            continue;
        const int across = axis == 0 ? 2 : 0;
        const int along = axis == 1 ? 2 : 1;
        IconFace out;
        constexpr std::array<std::array<float, 2>, 4> kCorners{ { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } } };
        for (std::size_t i = 0; i < 4; ++i) {
            glm::vec3 half(0.0f);
            half[axis] = side;
            half[across] = kCorners[i][0];
            half[along] = kCorners[i][1];
            const glm::vec3 point = centre + turn * (0.5f * part.size * half);
            out.corners[i] = { x + point.x * scale, y - point.y * scale };
            const glm::vec3 local = part.base + 0.5f * (half + 1.0f) * part.size / 16.0f;
            out.coordinates[i] = { local[across], local[along] };
        }
        out.depth = (centre + seen * 0.5f * part.size[axis]).z;
        const glm::vec3 toLight = glm::normalize(glm::vec3(-0.45f, 0.95f, 0.75f));
        out.shade = 0.42f + 0.75f * std::max(0.0f, glm::dot(seen, toLight));
        out.layer = static_cast<std::uint32_t>(part.tiles[static_cast<std::size_t>(face)]) * 2 + (axis == 1 ? 1 : 0);
        out.tint = part.tint;
        faces.push_back(out);
    }
}
}

void drawFigure(Engine::Render::InterfaceCanvas& canvas,
                const Engine::Render::Area& area,
                const std::vector<Engine::Render::AvatarInstance>& parts,
                float turn,
                float tallest)
{
    ItemModel model;
    model.iconTurn = about(kX, 7.0f) * glm::angleAxis(turn - 0.5f * std::numbers::pi_v<float>, kY);
    const float height = parts.empty() ? tallest : tallest / parts.front().scale;
    model.iconMiddle = { 0.0f, 0.5f * height };
    std::vector<IconFace> faces;
    const float scale = std::min(area.height / height, area.width / (0.62f * height));
    for (const Engine::Render::AvatarInstance& instance : parts) {
        ModelPart part;
        part.turn = glm::quat(instance.rotation.w, instance.rotation.x, instance.rotation.y, instance.rotation.z);
        part.size = instance.size;
        part.centre = instance.position / instance.scale + part.turn * (0.5f * part.size);
        part.base = instance.base;
        for (std::size_t face = 0; face < part.tiles.size(); ++face)
            part.tiles[face] = static_cast<BlockTile>((face < 4 ? instance.tilesLow : instance.tilesHigh) >> (8 * (face & 3)) & 255u);
        part.tint = instance.tint;
        addFaces(faces, model, part, scale, area.centerX(), area.centerY());
    }
    std::stable_sort(faces.begin(), faces.end(), [](const IconFace& a, const IconFace& b) { return a.depth < b.depth; });
    for (const IconFace& face : faces)
        canvas.surface(face.corners, face.coordinates, face.layer, { face.shade, face.shade, face.shade, 1.0f }, face.tint);
}

std::uint32_t packTint(std::uint32_t srgb, float amount) noexcept
{
    const auto alpha = static_cast<std::uint32_t>(std::lround(std::clamp(amount, 0.0f, 1.0f) * 255.0f));
    return (srgb >> 16 & 255u) | (srgb >> 8 & 255u) << 8 | (srgb & 255u) << 16 | alpha << 24;
}

std::uint32_t packTiles(const std::array<BlockTile, 6>& tiles, std::size_t first) noexcept
{
    std::uint32_t packed = 0;
    for (std::size_t i = 0; i < 4 && first + i < tiles.size(); ++i)
        packed |= static_cast<std::uint32_t>(tiles[first + i]) << (8 * i);
    return packed;
}

const ItemModel& itemModel(ItemId id)
{
    static std::unordered_map<ItemId, ItemModel> models;
    if (const auto found = models.find(id); found != models.end())
        return found->second;
    return models.emplace(id, makeModel(id)).first->second;
}

void appendItem(std::vector<Engine::Render::AvatarInstance>& out, const ItemModel& model, const ItemPlacement& placement, BlockLight light)
{
    const float unit = placement.size / 16.0f;
    for (const ModelPart& part : model.parts) {
        if (part.iconOnly)
            continue;
        const glm::quat turn = placement.turn * part.turn;
        Engine::Render::AvatarInstance instance;
        instance.rotation = { turn.x, turn.y, turn.z, turn.w };
        instance.position = placement.centre + placement.turn * (part.centre * unit) - turn * (0.5f * part.size * unit);
        instance.scale = unit;
        instance.size = part.size;
        instance.base = part.base;
        instance.skyLight = light.sky;
        instance.blockLight = light.block;
        instance.tilesLow = packTiles(part.tiles, 0);
        instance.tilesHigh = packTiles(part.tiles, 4);
        instance.tint = part.tint;
        instance.form = part.form != 0 ? part.form : Engine::Render::softForm(part.size, 0.14f, 0.45f);
        out.push_back(instance);
    }
}

void drawItemIcon(Engine::Render::InterfaceCanvas& canvas, const Engine::Render::Area& area, ItemId id, float alpha)
{
    if (id == kNoItem)
        return;
    const ItemModel& model = itemModel(id);
    const float scale = kIconFill * std::min(area.width, area.height) / model.iconSpan;
    static thread_local std::vector<IconFace> faces;
    faces.clear();
    for (const ModelPart& part : model.parts)
        addFaces(faces, model, part, scale, area.centerX(), area.centerY());
    std::stable_sort(faces.begin(), faces.end(), [](const IconFace& a, const IconFace& b) { return a.depth < b.depth; });
    for (const IconFace& face : faces)
        canvas.surface(face.corners, face.coordinates, face.layer, { face.shade, face.shade, face.shade, alpha }, face.tint);
}
}
