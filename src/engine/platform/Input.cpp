#include "Input.hpp"

#include <GLFW/glfw3.h>

namespace Engine::Platform {

namespace {
// GLFW delivers scrolling through a callback. There is one window, so the
// callback adds to this and update() collects it.
double pendingScroll = 0.0;

void onScroll(GLFWwindow*, double, double yOffset)
{
    pendingScroll += yOffset;
}
}  // namespace

Input::Input(GLFWwindow* window) : window(window)
{
    // A click shorter than one frame is still seen by the next update.
    glfwSetInputMode(window, GLFW_STICKY_MOUSE_BUTTONS, GLFW_TRUE);
    glfwSetScrollCallback(window, onScroll);
    setMouseCaptured(true);
}

bool Input::windowFocused() const
{
    return glfwGetWindowAttrib(window, GLFW_FOCUSED) == GLFW_TRUE;
}

void Input::setMouseCaptured(bool shouldCapture)
{
    if (captured == shouldCapture || (shouldCapture && !windowFocused()))
        return;

    captured = shouldCapture;
    glfwSetInputMode(window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    if (glfwRawMouseMotionSupported())
        glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, captured ? GLFW_TRUE : GLFW_FALSE);

    // Changing the cursor mode can warp the cursor. Skip that jump.
    haveLastPosition = false;
}

void Input::update()
{
    dx = 0.0;
    dy = 0.0;
    leftClick = false;
    rightClick = false;
    leftHeld = false;
    rightHeld = false;
    scroll = 0.0;
    const double scrolled = pendingScroll;
    pendingScroll = 0.0;

    if (!windowFocused()) {
        setMouseCaptured(false);
        haveLastPosition = false;
        escapePress = {};
        leftPress = {};
        rightPress = {};
        return;
    }

    const bool escapeDown = glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS;
    if (escapePress(escapeDown))
        setMouseCaptured(false);

    const bool wasCaptured = captured;
    const bool left = leftPress(glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS);
    const bool right = rightPress(glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS);
    if (left && !escapeDown)
        setMouseCaptured(true);
    leftClick = left && wasCaptured && captured;
    rightClick = right && wasCaptured && captured;
    leftHeld = captured && glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    rightHeld = captured && glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
    if (captured)
        scroll = scrolled;

    if (!captured)
        return;

    double x = 0.0;
    double y = 0.0;
    glfwGetCursorPos(window, &x, &y);
    if (haveLastPosition) {
        dx = x - lastX;
        dy = y - lastY;
    }
    lastX = x;
    lastY = y;
    haveLastPosition = true;
}

bool Input::keyDown(int glfwKey) const
{
    return windowFocused() && glfwGetKey(window, glfwKey) == GLFW_PRESS;
}

}  // namespace Engine::Platform
