#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

namespace Game {
enum class Tone : std::uint8_t { Said, Info, Good, Bad, Quiet };

struct ChatLine {
    std::string text;
    Tone tone = Tone::Said;
    float age = 0.0f;
};

class Chat {
   public:
    void say(std::string_view text, Tone tone = Tone::Info);
    void remember(std::string_view entered);
    std::string recall(int direction, std::string_view current);
    void update(float seconds);
    const std::deque<ChatLine>& lines() const noexcept { return shown; }
    void clear();

   private:
    static constexpr std::size_t kMostLines = 120;
    static constexpr std::size_t kMostEntered = 50;

    std::deque<ChatLine> shown;
    std::vector<std::string> entered;
    std::size_t place = 0;
};
}
