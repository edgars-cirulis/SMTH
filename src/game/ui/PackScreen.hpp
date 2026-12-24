#pragma once

#include "JournalScreen.hpp"
#include "Ui.hpp"
#include "game/Session.hpp"
#include "game/items/Recipes.hpp"

#include <array>
#include <optional>
#include <string>
#include <utility>

namespace Game {
class PackScreen {
   public:
    void open(const OpenStation& wanted);
    bool isOpen() const noexcept { return station.kind != Station::None; }
    void close(Session& session);
    void update(Ui& ui, Session& session);
    std::optional<CharacterTab> takeTabWish() noexcept { return std::exchange(tabWanted, std::nullopt); }

   private:
    void survival(Ui& ui, Session& session);
    void creative(Ui& ui, Session& session);
    void packSlots(Ui& ui, Session& session, float x, float y);
    void craftingGrid(Ui& ui, Session& session, float x, float y, std::size_t side);
    void recipeBook(Ui& ui, Session& session, const Area& area);
    void furnace(Ui& ui, Session& session, const Area& area);
    void chest(Ui& ui, Session& session, float x, float y);
    void figure(Ui& ui, const Session& session, const Area& area);
    void useSlot(Ui& ui, Session& session, const Area& area, ItemStack& stack, bool own, std::size_t index = kPackSize);
    bool takeResult(Ui& ui, Session& session, ItemStack& from);
    void quickMove(Session& session, ItemStack& stack, bool own, std::size_t index);

    OpenStation station;
    ItemStack held;
    std::array<ItemStack, 9> grid{};
    std::size_t page = 1;
    std::size_t creativeTab = 0;
    int offset = 0;
    std::string search;
    bool onlyReady = false;
    std::optional<CharacterTab> tabWanted;
};
}
