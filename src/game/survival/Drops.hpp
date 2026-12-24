#pragma once

#include "engine/voxel/ChunkManager.hpp"
#include "game/Dice.hpp"
#include "game/items/Inventory.hpp"
#include "game/items/ItemModels.hpp"
#include "game/mobs/Body.hpp"

#include <functional>
#include <string>
#include <vector>

namespace Game {
struct Drop {
    Body body;
    glm::dvec3 previous{ 0.0 };
    ItemStack stack;
    float age = 0.0f;
    float delay = 0.5f;
};

struct Spark {
    glm::dvec3 position{ 0.0 };
    glm::dvec3 previous{ 0.0 };
    glm::dvec3 velocity{ 0.0 };
    int value = 1;
    float age = 0.0f;
};

class Drops {
   public:
    struct Gathered {
        std::vector<ItemStack> items;
        int experience = 0;
    };

    void toss(const ItemStack& stack, const glm::dvec3& position, const glm::dvec3& velocity, float delay = 0.5f);
    void scatter(const std::vector<ItemStack>& stacks, const glm::dvec3& position, float delay = 0.4f);
    void spill(int experience, const glm::dvec3& position);
    Gathered tick(float seconds, const Engine::Voxel::ChunkManager& world, const glm::dvec3& collector, Inventory* pack);
    void append(std::vector<Engine::Render::AvatarInstance>& out,
                const glm::dvec3& origin,
                const glm::dvec3& eyes,
                float blend,
                const std::function<BlockLight(const glm::dvec3&)>& light) const;

    std::size_t count() const noexcept { return drops.size(); }
    void clear();
    std::string save() const;
    void load(const std::string& text);

   private:
    void merge();

    std::vector<Drop> drops;
    std::vector<Spark> sparks;
    Dice dice{ 77 };
};
}
