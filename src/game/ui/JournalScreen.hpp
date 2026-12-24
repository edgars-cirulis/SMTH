#pragma once

#include "Ui.hpp"
#include "game/Session.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace Game {
enum class CharacterTab : std::uint8_t { Pack, Skills, Goals, Story, Travel };

std::optional<CharacterTab> drawCharacterTabs(Ui& ui, const Session& session, const Area& window, CharacterTab current);

class JournalScreen {
   public:
    void open(BookPage wanted);
    bool isOpen() const noexcept { return page != BookPage::None; }
    void close() noexcept { page = BookPage::None; }
    bool takePackWish() noexcept { return std::exchange(packWanted, false); }
    void update(Ui& ui, Session& session);

   private:
    void skillPage(Ui& ui, Session& session, const Area& window);
    void goalPage(Ui& ui, const Session& session, const Area& window);
    void storyPage(Ui& ui, const Session& session, const Area& window);
    void travelPage(Ui& ui, Session& session, const Area& window);

    BookPage page = BookPage::None;
    bool packWanted = false;
    int offset = 0;
    std::size_t leaf = 0;
};
}
