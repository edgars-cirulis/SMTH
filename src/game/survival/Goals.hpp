#pragma once

#include "game/items/Items.hpp"
#include "game/mobs/MobKinds.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Game {
enum class Feat : std::uint8_t {
    Got,
    GotLog,
    Slew,
    Slept,
    Ate,
    Bred,
    Tamed,
    Harvested,
    Village,
    Crypt,
    Recalled,
    Deep,
    High,
    Day,
    Armored,
    Waystone,
    RiftClosed,
    Parried,
    Skilled,
    Wandered,
    Champion,
    Masterwork,
};

struct Goal {
    std::string_view id;
    std::string_view title;
    std::string_view hint;
    ItemId icon;
    Feat feat;
    int subject;
    int experience;
};

std::span<const Goal> goals();

class Journal {
   public:
    std::vector<const Goal*> note(Feat feat, int subject = 0);
    bool done(const Goal& goal) const;
    std::size_t doneCount() const noexcept { return finished.size(); }
    const Goal* next() const;
    const std::vector<std::string>& ids() const noexcept { return finished; }
    void restore(const std::vector<std::string>& ids);
    void expectWaystones(bool there) noexcept { stones = there; }

   private:
    std::vector<std::string> finished;
    bool stones = true;
};
}
