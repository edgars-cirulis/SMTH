#pragma once

#include <cstdio>
#include <format>
#include <string>
#include <utility>

namespace Engine {

// Diagnostic output to stderr. Silent unless ARKVION_DIAGNOSTICS is defined, which
// the build does for Debug and RelWithDebInfo.
template <typename... Args>
void logInfo([[maybe_unused]] std::format_string<Args...> format, [[maybe_unused]] Args&&... args)
{
#if defined(ARKVION_DIAGNOSTICS)
    const std::string line = std::format(format, std::forward<Args>(args)...);
    std::fprintf(stderr, "%s\n", line.c_str());
#endif
}

}  // namespace Engine
