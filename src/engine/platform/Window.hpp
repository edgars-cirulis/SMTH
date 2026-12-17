#pragma once

struct GLFWwindow;

namespace Engine::Platform {

struct FramebufferSize {
    int width = 0;
    int height = 0;
};

// A GLFW window without a client API, ready for a Vulkan surface. Owns the GLFW
// library for its lifetime, so create only one.
class Window {
   public:
    Window(int width, int height, const char* title);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    GLFWwindow* handle() const noexcept { return window; }
    bool shouldClose() const;
    void pollEvents() const;
    FramebufferSize framebufferSize() const;
    // Blocks while the window is minimized. False if it is being closed.
    bool waitWhileMinimized() const;
    // True once after the framebuffer size changes.
    bool consumeResize() noexcept;

   private:
    GLFWwindow* window = nullptr;
    bool resized = false;
};

}  // namespace Engine::Platform
