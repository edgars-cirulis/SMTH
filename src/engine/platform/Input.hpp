#pragma once

#include "KeyPress.hpp"

struct GLFWwindow;

namespace Engine::Platform {

// Polled keyboard and mouse-look state. A click captures the cursor, Escape
// releases it, and nothing is reported while the window is unfocused.
class Input {
   public:
    explicit Input(GLFWwindow* window);

    // Call once per frame, after polling window events.
    void update();

    bool keyDown(int glfwKey) const;
    bool windowFocused() const;
    bool mouseCaptured() const noexcept { return captured; }
    // Cursor movement between the last two updates while captured.
    double mouseDx() const noexcept { return dx; }
    double mouseDy() const noexcept { return dy; }
    // Left and right clicks seen by the last update. The click that captures
    // the mouse is not reported.
    bool primaryClicked() const noexcept { return leftClick; }
    bool secondaryClicked() const noexcept { return rightClick; }
    // The buttons are down while the mouse is captured.
    bool primaryHeld() const noexcept { return leftHeld; }
    bool secondaryHeld() const noexcept { return rightHeld; }
    // Mouse wheel notches between the last two updates while captured; positive
    // is away from the user.
    double scrollNotches() const noexcept { return scroll; }

   private:
    void setMouseCaptured(bool shouldCapture);

    GLFWwindow* window;
    double lastX = 0.0;
    double lastY = 0.0;
    double dx = 0.0;
    double dy = 0.0;
    bool haveLastPosition = false;
    bool captured = false;
    bool leftClick = false;
    bool rightClick = false;
    bool leftHeld = false;
    bool rightHeld = false;
    double scroll = 0.0;
    KeyPress escapePress;
    KeyPress leftPress;
    KeyPress rightPress;
};

}  // namespace Engine::Platform
