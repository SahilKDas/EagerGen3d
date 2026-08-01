#pragma once

#include "camera.hpp"
#include "command_console.hpp"

#define GLFW_INCLUDE_VULKAN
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
    void setTitle(const char* title) const;
    [[nodiscard]] GLFWwindow* handle() const { return handle_; }
    [[nodiscard]] CommandConsole& console() { return console_; }
    [[nodiscard]] const CommandConsole& console() const { return console_; }

private:
    static void characterCallback(GLFWwindow* window, unsigned int codepoint);
    static void keyCallback(GLFWwindow* window, int key, int scanCode, int action, int modifiers);
    void setConsoleActive(bool active);

    GLFWwindow* handle_{};
    double previousMouseX_{};
    double previousMouseY_{};
    bool firstMouseSample_{true};
    bool captureMouseEnabled_{true};
    CommandConsole console_;
};

} // namespace eager
