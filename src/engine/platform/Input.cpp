#include "Input.hpp"

#include <GLFW/glfw3.h>

#include <utility>

namespace Engine::Platform {
namespace {
double pendingScroll = 0.0;
std::vector<KeyEvent> pendingKeys;
std::u32string pendingCharacters;

void onScroll(GLFWwindow*, double, double yOffset)
{
    pendingScroll += yOffset;
}

void onKey(GLFWwindow*, int key, int, int action, int)
{
    if (action != GLFW_RELEASE)
        pendingKeys.push_back({ key, action == GLFW_REPEAT, pendingCharacters.size() });
}

void onCharacter(GLFWwindow*, unsigned int code)
{
    pendingCharacters.push_back(static_cast<char32_t>(code));
}
}

Input::Input(GLFWwindow* window) : window(window)
{
    glfwSetInputMode(window, GLFW_STICKY_MOUSE_BUTTONS, GLFW_TRUE);
    glfwSetScrollCallback(window, onScroll);
    glfwSetKeyCallback(window, onKey);
    glfwSetCharCallback(window, onCharacter);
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

    haveLastPosition = false;
}

void Input::setMenuOpen(bool open)
{
    if (menu == open)
        return;
    menu = open;
    setMouseCaptured(!open);
}

void Input::update()
{
    dx = 0.0;
    dy = 0.0;
    leftClick = false;
    rightClick = false;
    middleClick = false;
    leftHeld = false;
    rightHeld = false;
    scroll = 0.0;
    const double scrolled = std::exchange(pendingScroll, 0.0);
    keys = std::exchange(pendingKeys, {});
    characters = std::exchange(pendingCharacters, {});

    if (!windowFocused()) {
        setMouseCaptured(false);
        haveLastPosition = false;
        escapePress = {};
        leftPress = {};
        rightPress = {};
        middlePress = {};
        return;
    }

    const bool escapeDown = glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS;
    if (escapePress(escapeDown) && !menu)
        setMouseCaptured(false);

    const bool wasCaptured = captured;
    const bool left = leftPress(glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS);
    const bool right = rightPress(glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS);
    const bool middle = middlePress(glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS);

    if (menu) {
        leftClick = left;
        rightClick = right;
        middleClick = middle;
        leftHeld = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
        rightHeld = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
        scroll = scrolled;
        double x = 0.0;
        double y = 0.0;
        glfwGetCursorPos(window, &x, &y);
        int windowWidth = 0;
        int windowHeight = 0;
        int framebufferWidth = 0;
        int framebufferHeight = 0;
        glfwGetWindowSize(window, &windowWidth, &windowHeight);
        glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
        cursorXPixels = windowWidth > 0 ? x * framebufferWidth / windowWidth : x;
        cursorYPixels = windowHeight > 0 ? y * framebufferHeight / windowHeight : y;
        return;
    }

    if (left && !escapeDown)
        setMouseCaptured(true);
    leftClick = left && wasCaptured && captured;
    rightClick = right && wasCaptured && captured;
    middleClick = middle && wasCaptured && captured;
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

std::string Input::clipboard() const
{
    const char* text = glfwGetClipboardString(window);
    return text ? text : "";
}

bool Input::keyDown(int glfwKey) const
{
    return windowFocused() && glfwGetKey(window, glfwKey) == GLFW_PRESS;
}
}
