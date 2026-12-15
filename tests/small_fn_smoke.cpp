// SmallFn lifetime, move and empty-call regression coverage.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <stdexcept>
#include "engine/core/SmallFn.hpp"

int main()
{
    int value = 0;
    SmallFn<void()> callback = [&value]() noexcept { ++value; };
    SmallFn<void()> moved = std::move(callback);
    assert(!callback);
    moved();
    assert(value == 1);
    moved = nullptr;
    bool threw = false;
    try {
        moved();
    } catch (const std::bad_function_call&) {
        threw = true;
    }
    assert(threw);
}
