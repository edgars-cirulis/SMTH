#include "App.hpp"

#include <cstdio>
#include <exception>
#include <filesystem>
#include <iterator>
#include <system_error>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace {
void enterExecutableDirectory()
{
    std::error_code error;
    std::filesystem::path executable;
#if defined(_WIN32)
    wchar_t buffer[32768];
    const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0 || length >= std::size(buffer))
        return;
    executable.assign(buffer, buffer + length);
#else
    executable = std::filesystem::read_symlink("/proc/self/exe", error);
    if (error)
        return;
#endif
    std::filesystem::current_path(executable.parent_path(), error);
}

void reportFatal(const char* message)
{
    std::fprintf(stderr, "Fatal error: %s\n", message);
#if defined(_WIN32)
    MessageBoxA(nullptr, message, "Fatal error", MB_OK | MB_ICONERROR);
#endif
}
}

int main()
{
    enterExecutableDirectory();
    try {
        Game::App app;
        app.run();
        return 0;
    } catch (const std::exception& e) {
        reportFatal(e.what());
    } catch (...) {
        reportFatal("unknown exception");
    }
    return 1;
}
