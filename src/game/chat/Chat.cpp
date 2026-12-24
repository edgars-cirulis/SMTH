#include "Chat.hpp"

namespace Game {
void Chat::say(std::string_view text, Tone tone)
{
    shown.push_back({ std::string(text), tone, 0.0f });
    if (shown.size() > kMostLines)
        shown.pop_front();
}

void Chat::remember(std::string_view text)
{
    if (!text.empty() && (entered.empty() || entered.back() != text)) {
        entered.emplace_back(text);
        if (entered.size() > kMostEntered)
            entered.erase(entered.begin());
    }
    place = entered.size();
}

std::string Chat::recall(int direction, std::string_view current)
{
    if (entered.empty())
        return std::string(current);
    if (direction < 0 && place > 0)
        --place;
    else if (direction > 0 && place < entered.size())
        ++place;
    return place < entered.size() ? entered[place] : std::string();
}

void Chat::update(float seconds)
{
    for (ChatLine& line : shown)
        line.age += seconds;
}

void Chat::clear()
{
    shown.clear();
}
}
