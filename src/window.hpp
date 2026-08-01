#pragma once

#include "camera.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <string_view>

namespace eager {

struct InputFrame {
    MovementInput movement;
    float mouseDeltaX{};
    float mouseDeltaY{};
    int framebufferWidth{};
    int framebufferHeight{};
    bool closeRequested{};
};

class Window {
public:
    Window(int width, int height, std::string_view title, bool captureMouse = true);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    [[nodiscard]] InputFrame pollInput();
    void swapBuffers() const;
    [[nodiscard]] GLFWwindow* handle() const { return handle_; }

private:
    GLFWwindow* handle_{};
    double previousMouseX_{};
    double previousMouseY_{};
    bool firstMouseSample_{true};
};

} // namespace eager
