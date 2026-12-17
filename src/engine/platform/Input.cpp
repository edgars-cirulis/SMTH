#include "Input.hpp"

#include <GLFW/glfw3.h>

namespace Engine::Platform {

Input::Input(GLFWwindow* window) : window(window)
{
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

    if (!windowFocused()) {
        setMouseCaptured(false);
        haveLastPosition = false;
        escapePress = {};
        clickPress = {};
        return;
    }

    const bool escapeDown = glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS;
    if (escapePress(escapeDown))
        setMouseCaptured(false);

    const bool clicked = clickPress(glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS);
    if (clicked && !escapeDown)
        setMouseCaptured(true);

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
