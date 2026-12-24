#pragma once

#include "Ui.hpp"
#include "game/Session.hpp"

#include <string>
#include <vector>

namespace Game {
struct ChatBox {
    bool open = false;
    std::string text;
    std::vector<std::string> options;
    std::size_t option = 0;
    bool completing = false;
};

struct HudChoices {
    bool hint = false;
    bool details = false;
};

void drawHud(Ui& ui, const Session& session, const HudChoices& choices);
void drawNotices(Ui& ui, const Session& session);
void drawChat(Ui& ui, const Session& session, const ChatBox& box);
float drawStatus(Ui& ui, const Session& session, const Area& bar);
Area hotbarArea(const Ui& ui);
}
