#pragma once

#include <charconv>
#include <concepts>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace Game {
class Record {
   public:
    static Record parse(std::string_view text);
    std::string text() const;

    void set(std::string_view key, std::string_view value);
    void set(std::string_view key, const char* value) { set(key, std::string_view(value)); }
    void set(std::string_view key, bool value) { set(key, std::string_view(value ? "1" : "0")); }
    template <typename Number>
        requires std::is_arithmetic_v<Number>
    void set(std::string_view key, Number value)
    {
        char buffer[64];
        const std::to_chars_result end = std::to_chars(buffer, buffer + sizeof(buffer), value);
        set(key, std::string_view(buffer, static_cast<std::size_t>(end.ptr - buffer)));
    }

    std::optional<std::string_view> find(std::string_view key) const;
    std::string get(std::string_view key, std::string_view missing) const;
    std::string get(std::string_view key, const char* missing) const { return get(key, std::string_view(missing)); }
    bool get(std::string_view key, bool missing) const;
    template <typename Number>
        requires std::is_arithmetic_v<Number>
    Number get(std::string_view key, Number missing) const
    {
        const std::optional<std::string_view> value = find(key);
        return value ? number(*value, missing) : missing;
    }

    template <typename Number>
    static Number number(std::string_view text, Number missing)
    {
        Number value{};
        const std::from_chars_result end = std::from_chars(text.data(), text.data() + text.size(), value);
        return end.ec == std::errc{} && end.ptr == text.data() + text.size() ? value : missing;
    }

   private:
    std::vector<std::pair<std::string, std::string>> entries;
};

std::vector<std::string_view> splitText(std::string_view text, char separator);
std::vector<std::string_view> splitText(std::string&& text, char separator) = delete;
}
