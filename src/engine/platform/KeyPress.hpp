#pragma once

namespace Engine::Platform {

// Turns a held state into one event on the update where it starts.
class KeyPress {
   public:
    bool operator()(bool isDown) noexcept
    {
        const bool pressed = isDown && !wasDown;
        wasDown = isDown;
        return pressed;
    }

   private:
    bool wasDown = false;
};

}  // namespace Engine::Platform
