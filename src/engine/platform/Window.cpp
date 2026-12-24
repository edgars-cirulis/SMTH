#include "Window.hpp"

#include <GLFW/glfw3.h>

#include <stdexcept>
#include <utility>

namespace Engine::Platform {
Window::Window(int width, int height, const char* title)
{
    if (!glfwInit())
        throw std::runtime_error("glfwInit failed");

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    window = glfwCreateWindow(width, height, title, nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        throw std::runtime_error("glfwCreateWindow failed");
    }

    glfwSetWindowUserPointer(window, this);
    glfwSetFramebufferSizeCallback(
        window, [](GLFWwindow* handle, int, int) { static_cast<Window*>(glfwGetWindowUserPointer(handle))->resized = true; });
}

Window::~Window()
{
    glfwDestroyWindow(window);
    glfwTerminate();
}

bool Window::shouldClose() const
{
    return glfwWindowShouldClose(window) == GLFW_TRUE;
}

void Window::pollEvents() const
{
    glfwPollEvents();
}

FramebufferSize Window::framebufferSize() const
{
    FramebufferSize size;
    glfwGetFramebufferSize(window, &size.width, &size.height);
    return size;
}

bool Window::waitWhileMinimized() const
{
    for (FramebufferSize size = framebufferSize(); size.width == 0 || size.height == 0; size = framebufferSize()) {
        if (shouldClose())
            return false;
        glfwWaitEvents();
    }
    return true;
}

void Window::setFullscreen(bool on)
{
    if (on == fullscreen)
        return;
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
    if (on && !mode)
        return;
    fullscreen = on;
    if (on) {
        glfwGetWindowPos(window, &windowedX, &windowedY);
        glfwGetWindowSize(window, &windowedWidth, &windowedHeight);
        glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
    } else {
        glfwSetWindowMonitor(window, nullptr, windowedX, windowedY, windowedWidth, windowedHeight, GLFW_DONT_CARE);
    }
}

bool Window::consumeResize() noexcept
{
    return std::exchange(resized, false);
}
}
