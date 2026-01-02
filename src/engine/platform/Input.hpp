#pragma once

#include "KeyPress.hpp"

struct GLFWwindow;

namespace Engine::Platform {
class Input {
   public:
    explicit Input(GLFWwindow* window);

    void update();

    bool keyDown(int glfwKey) const;
    bool windowFocused() const;
    bool mouseCaptured() const noexcept { return captured; }
    double mouseDx() const noexcept { return dx; }
    double mouseDy() const noexcept { return dy; }
    bool primaryClicked() const noexcept { return leftClick; }
    bool secondaryClicked() const noexcept { return rightClick; }
    bool middleClicked() const noexcept { return middleClick; }
    bool primaryHeld() const noexcept { return leftHeld; }
    bool secondaryHeld() const noexcept { return rightHeld; }
    double scrollNotches() const noexcept { return scroll; }

    void setMenuOpen(bool open);
    bool menuOpen() const noexcept { return menu; }
    bool menuClicked() const noexcept { return menuClick; }
    double cursorX() const noexcept { return cursorXPixels; }
    double cursorY() const noexcept { return cursorYPixels; }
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
}
