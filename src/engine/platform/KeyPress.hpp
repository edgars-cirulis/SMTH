#pragma once

namespace Engine::Platform {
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
}
