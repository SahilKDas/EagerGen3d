#include "window.hpp"

#include <stdexcept>
#include <string>

namespace eager {

Window::Window(int width, int height, std::string_view title, bool captureMouse) {
    if (glfwInit() != GLFW_TRUE) {
        throw std::runtime_error("GLFW initialization failed");
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_DEPTH_BITS, 24);
    glfwWindowHint(GLFW_SAMPLES, 0);

    const std::string ownedTitle(title);
    handle_ = glfwCreateWindow(width, height, ownedTitle.c_str(), nullptr, nullptr);
    if (handle_ == nullptr) {
        glfwTerminate();
        throw std::runtime_error("GLFW window creation failed; OpenGL 3.3 is required");
    }
    glfwMakeContextCurrent(handle_);
    glfwSwapInterval(1);
    if (captureMouse) {
        glfwSetInputMode(handle_, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        if (glfwRawMouseMotionSupported() == GLFW_TRUE) {
            glfwSetInputMode(handle_, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
        }
    }
}

Window::~Window() {
    if (handle_ != nullptr) {
        glfwDestroyWindow(handle_);
    }
    glfwTerminate();
}

InputFrame Window::pollInput() {
    glfwPollEvents();
    if (glfwGetKey(handle_, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
        glfwSetWindowShouldClose(handle_, GLFW_TRUE);
    }

    auto axis = [&](int positiveKey, int negativeKey) {
        return static_cast<float>((glfwGetKey(handle_, positiveKey) == GLFW_PRESS) -
                                  (glfwGetKey(handle_, negativeKey) == GLFW_PRESS));
    };
    InputFrame input{};
    input.movement.forward = axis(GLFW_KEY_W, GLFW_KEY_S);
    input.movement.right = axis(GLFW_KEY_D, GLFW_KEY_A);
    input.movement.vertical = axis(GLFW_KEY_SPACE, GLFW_KEY_LEFT_SHIFT);
    input.movement.sprint = glfwGetKey(handle_, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS;

    double mouseX{};
    double mouseY{};
    glfwGetCursorPos(handle_, &mouseX, &mouseY);
    if (firstMouseSample_) {
        previousMouseX_ = mouseX;
        previousMouseY_ = mouseY;
        firstMouseSample_ = false;
    }
    input.mouseDeltaX = static_cast<float>(mouseX - previousMouseX_);
    input.mouseDeltaY = static_cast<float>(previousMouseY_ - mouseY);
    previousMouseX_ = mouseX;
    previousMouseY_ = mouseY;

    glfwGetFramebufferSize(handle_, &input.framebufferWidth, &input.framebufferHeight);
    input.closeRequested = glfwWindowShouldClose(handle_) == GLFW_TRUE;
    return input;
}

void Window::swapBuffers() const { glfwSwapBuffers(handle_); }

} // namespace eager
