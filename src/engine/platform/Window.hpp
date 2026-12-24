#pragma once

struct GLFWwindow;

namespace Engine::Platform {
struct FramebufferSize {
    int width = 0;
    int height = 0;
};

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
    bool waitWhileMinimized() const;
    bool consumeResize() noexcept;
    void setFullscreen(bool on);

   private:
    GLFWwindow* window = nullptr;
    bool resized = false;
    bool fullscreen = false;
    int windowedX = 0;
    int windowedY = 0;
    int windowedWidth = 0;
    int windowedHeight = 0;
};
}
