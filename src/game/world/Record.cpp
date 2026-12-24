#include "Record.hpp"

#include <algorithm>

namespace Game {
std::vector<std::string_view> splitText(std::string_view text, char separator)
{
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = std::min(text.find(separator, start), text.size());
        parts.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return parts;
}

Record Record::parse(std::string_view text)
{
    Record record;
    for (const std::string_view line : splitText(text, '\n')) {
        const std::size_t split = line.find('=');
        if (split != std::string_view::npos)
            record.entries.emplace_back(line.substr(0, split), line.substr(split + 1));
    }
    return record;
}

std::string Record::text() const
{
    std::string out;
    for (const auto& [key, value] : entries) {
        out += key;
        out += '=';
        out += value;
        out += '\n';
    }
    return out;
}

void Record::set(std::string_view key, std::string_view value)
{
    std::string clean(value);
    std::replace(clean.begin(), clean.end(), '\n', ' ');
    for (auto& [name, held] : entries) {
        if (name == key) {
            held = std::move(clean);
            return;
        }
    }
    entries.emplace_back(std::string(key), std::move(clean));
}

std::optional<std::string_view> Record::find(std::string_view key) const
{
    for (const auto& [name, value] : entries)
        if (name == key)
            return value;
    return std::nullopt;
}

std::string Record::get(std::string_view key, std::string_view missing) const
{
    return std::string(find(key).value_or(missing));
}

bool Record::get(std::string_view key, bool missing) const
{
    const std::optional<std::string_view> value = find(key);
    return value ? *value == "1" : missing;
}
}
