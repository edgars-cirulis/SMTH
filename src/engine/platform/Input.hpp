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
    // The middle button went down during the last update, while the mouse is captured.
    bool middleClicked() const noexcept { return middleClick; }
    // The buttons are down while the mouse is captured.
    bool primaryHeld() const noexcept { return leftHeld; }
    bool secondaryHeld() const noexcept { return rightHeld; }
    // Mouse wheel notches between the last two updates while captured; positive
    // is away from the user.
    double scrollNotches() const noexcept { return scroll; }

    // While a menu is open the cursor is free and visible, clicks go to the menu (and do not capture the
    // mouse), and cursorX() and cursorY() follow it. Turning it off captures the mouse again.
    void setMenuOpen(bool open);
    bool menuOpen() const noexcept { return menu; }
    // The left button went down during the last update, with a menu open.
    bool menuClicked() const noexcept { return menuClick; }
    // Position of the cursor in framebuffer pixels, from the top-left corner of the window.
    double cursorX() const noexcept { return cursorXPixels; }
    double cursorY() const noexcept { return cursorYPixels; }
    // Escape went down during the last update.
    bool escapePressed() const noexcept { return escapeEdge; }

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
    bool middleClick = false;
    bool menu = false;
    bool menuClick = false;
    bool escapeEdge = false;
    double cursorXPixels = 0.0;
    double cursorYPixels = 0.0;
    double scroll = 0.0;
    KeyPress escapePress;
    KeyPress leftPress;
    KeyPress rightPress;
    KeyPress middlePress;
};

}  // namespace Engine::Platform
