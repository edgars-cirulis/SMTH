#include "Chronicle.hpp"

#include "game/world/Record.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace Game {
namespace {
constexpr std::array<LorePage, 12> kPages{ {
    { "The Vessel", "We did not build the Ark to cross a sea. We built it to cross an ending, and we carried a world inside." },
    { "The First Morning",
      "When the hull opened there was no ground to stand on. So we sang the ground, and it came up out of the dark to listen." },
    { "Seven Stones",
      "Each circle has seven stones because seven of us kept watch. The eighth place is empty. It was always meant for you." },
    { "What the Runes Remember", "Touch the heart of a stone and it learns your name. Forget the road, and the stone will not." },
    { "On Iron", "The smiths say metal keeps the mood of the hand that shaped it. Work slowly. A hurried blade is a coward's friend." },
    { "The Crack", "Something followed us across. It has no body here, only edges. Where the edges meet, the air tears." },
    { "Those Who Fell Behind", "The hollow ones were ours once. They do not hate you. They are only looking for the way back in." },
    { "The Warden's Oath", "He swore to guard the door until the last of us had gone through. No one told him we were gone." },
    { "Songs for Deep Places", "Go down with a light and a reason. The deep keeps whatever forgets either one." },
    { "The Merchant's Lie",
      "There is no treasure at the end of the world, he told me. Then he asked, very quietly, which way I was walking." },
    { "Closing a Wound", "A tear can be shut. Stand near it, stay standing, and send back everything that steps out." },
    { "The Empty Place", "You have read us all now. Set the last stone where you like, and tell the ones who come after what you saw." },
} };

std::string clean(std::string text)
{
    std::replace_if(text.begin(), text.end(), [](char c) { return c == '\n' || c == '|' || c == '#'; }, ' ');
    return text;
}
}

std::span<const LorePage> lorePages() noexcept
{
    return kPages;
}

void Chronicle::record(int day, std::string text)
{
    history.push_back({ day, clean(std::move(text)) });
    if (history.size() > kMostDeeds)
        history.erase(history.begin());
}

bool Chronicle::discover(std::uint32_t id, const std::string& name)
{
    if (std::any_of(lands.begin(), lands.end(), [id](const FoundRegion& land) { return land.id == id; }))
        return false;
    lands.push_back({ id, clean(name) });
    return true;
}

bool Chronicle::attuned(Engine::Voxel::Int3 heart) const
{
    return std::any_of(waystones.begin(), waystones.end(), [heart](const FoundStone& stone) { return stone.heart == heart; });
}

bool Chronicle::attune(Engine::Voxel::Int3 heart, const std::string& name)
{
    if (attuned(heart))
        return false;
    waystones.push_back({ heart, clean(name) });
    return true;
}

const LorePage* Chronicle::readNext()
{
    return pages < kPages.size() ? &kPages[pages++] : nullptr;
}

std::string Chronicle::save() const
{
    std::string text = "state|" + std::to_string(pages) + "|" + std::to_string(riftsClosed) + "|" +
                       std::to_string(static_cast<int>(riftClock)) + "|" + (cryptSeen ? "1" : "0") + "\n";
    for (const FoundStone& stone : waystones)
        text += "stone|" + std::to_string(stone.heart.x) + "|" + std::to_string(stone.heart.y) + "|" + std::to_string(stone.heart.z) + "|" +
                stone.name + "\n";
    for (const FoundRegion& land : lands)
        text += "land|" + std::to_string(land.id) + "|" + land.name + "\n";
    for (const Deed& deed : history)
        text += "deed|" + std::to_string(deed.day) + "|" + deed.text + "\n";
    return text;
}

void Chronicle::load(std::string_view text)
{
    *this = Chronicle{};
    for (const std::string_view row : splitText(text, '\n')) {
        const std::vector<std::string_view> parts = splitText(row, '|');
        const auto number = [&parts](std::size_t i) { return Record::number<int>(parts[i], 0); };
        if (parts[0] == "state" && parts.size() >= 5) {
            pages = std::min(static_cast<std::size_t>(std::max(number(1), 0)), kPages.size());
            riftsClosed = std::max(number(2), 0);
            riftClock = static_cast<float>(std::clamp(number(3), 0, 100000));
            cryptSeen = number(4) != 0;
        } else if (parts[0] == "stone" && parts.size() >= 5) {
            attune({ number(1), number(2), number(3) }, std::string(parts[4]));
        } else if (parts[0] == "land" && parts.size() >= 3) {
            discover(Record::number<std::uint32_t>(parts[1], 0u), std::string(parts[2]));
        } else if (parts[0] == "deed" && parts.size() >= 3) {
            record(std::max(number(1), 1), std::string(parts[2]));
        }
    }
}
}
