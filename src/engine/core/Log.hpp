#pragma once

#include <cstdio>
#include <format>
#include <string>
#include <utility>

namespace Engine {
template <typename... Args>
void logWarning(std::format_string<Args...> format, Args&&... args)
{
    const std::string line = std::format(format, std::forward<Args>(args)...);
    std::fprintf(stderr, "%s\n", line.c_str());
}

template <typename... Args>
void logInfo([[maybe_unused]] std::format_string<Args...> format, [[maybe_unused]] Args&&... args)
{
#if defined(ARKVION_DIAGNOSTICS)
    logWarning(format, std::forward<Args>(args)...);
#endif
}
}
