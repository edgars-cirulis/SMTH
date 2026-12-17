#include "App.hpp"

#include <cstdio>
#include <exception>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace {
void reportFatal(const char* message)
{
    std::fprintf(stderr, "Fatal error: %s\n", message);
#if defined(_WIN32)
    MessageBoxA(nullptr, message, "Fatal error", MB_OK | MB_ICONERROR);
#endif
}
}  // namespace

int main()
{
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
