#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace Game {
class Session;

void runCommand(Session& session, std::string_view line);
std::vector<std::string> completeCommand(const Session& session, std::string_view line);
}
