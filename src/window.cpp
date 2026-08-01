#include "window.hpp"

#include <stdexcept>
#include <string>

namespace eager {

Window::Window(int width, int height, std::string_view title, bool captureMouse)
    : captureMouseEnabled_(captureMouse) {
    if (glfwInit() != GLFW_TRUE) {
        throw std::runtime_error("GLFW initialization failed");
    }
    if (glfwVulkanSupported() != GLFW_TRUE) {
        glfwTerminate();
        throw std::runtime_error("GLFW reports that Vulkan is unavailable");
    }
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

    const std::string ownedTitle(title);
    handle_ = glfwCreateWindow(width, height, ownedTitle.c_str(), nullptr, nullptr);
    if (handle_ == nullptr) {
        glfwTerminate();
        throw std::runtime_error("GLFW Vulkan window creation failed");
    }
    glfwSetWindowUserPointer(handle_, this);
    glfwSetCharCallback(handle_, characterCallback);
    glfwSetKeyCallback(handle_, keyCallback);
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

    auto axis = [&](int positiveKey, int negativeKey) {
        return static_cast<float>((glfwGetKey(handle_, positiveKey) == GLFW_PRESS) -
                                  (glfwGetKey(handle_, negativeKey) == GLFW_PRESS));
    };
    InputFrame input{};
    if (!console_.active()) {
        input.movement.forward = axis(GLFW_KEY_W, GLFW_KEY_S);
        input.movement.right = axis(GLFW_KEY_D, GLFW_KEY_A);
        input.movement.vertical = axis(GLFW_KEY_SPACE, GLFW_KEY_LEFT_SHIFT);
        input.movement.sprint = glfwGetKey(handle_, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS;
    }

    double mouseX{};
    double mouseY{};
    glfwGetCursorPos(handle_, &mouseX, &mouseY);
    if (firstMouseSample_) {
        previousMouseX_ = mouseX;
        previousMouseY_ = mouseY;
        firstMouseSample_ = false;
    }
    if (!console_.active() && captureMouseEnabled_) {
        input.mouseDeltaX = static_cast<float>(mouseX - previousMouseX_);
        input.mouseDeltaY = static_cast<float>(previousMouseY_ - mouseY);
    }
    previousMouseX_ = mouseX;
    previousMouseY_ = mouseY;

    glfwGetFramebufferSize(handle_, &input.framebufferWidth, &input.framebufferHeight);
    input.closeRequested = glfwWindowShouldClose(handle_) == GLFW_TRUE;
    return input;
}

void Window::setTitle(const char* title) const {
    if (handle_ != nullptr && title != nullptr) {
        glfwSetWindowTitle(handle_, title);
    }
}

void Window::setConsoleActive(bool active) {
    if (active) {
        console_.open();
        glfwSetInputMode(handle_, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        if (glfwRawMouseMotionSupported() == GLFW_TRUE) {
            glfwSetInputMode(handle_, GLFW_RAW_MOUSE_MOTION, GLFW_FALSE);
        }
    } else {
        if (captureMouseEnabled_) {
            glfwSetInputMode(handle_, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            if (glfwRawMouseMotionSupported() == GLFW_TRUE) {
                glfwSetInputMode(handle_, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
            }
        }
        firstMouseSample_ = true;
    }
}

void Window::characterCallback(GLFWwindow* window, unsigned int codepoint) {
    auto* self = static_cast<Window*>(glfwGetWindowUserPointer(window));
    if (self == nullptr || codepoint > 126U) {
        return;
    }
    if (!self->console_.active()) {
        if (codepoint == static_cast<unsigned int>('/')) {
            self->setConsoleActive(true);
        }
        return;
    }
    // The slash that opened the console is already present in the fixed buffer.
    self->console_.insert(static_cast<char>(codepoint));
}

void Window::keyCallback(GLFWwindow* window, int key, int, int action, int) {
    if (action != GLFW_PRESS && action != GLFW_REPEAT) {
        return;
    }
    auto* self = static_cast<Window*>(glfwGetWindowUserPointer(window));
    if (self == nullptr) {
        return;
    }
    if (!self->console_.active()) {
        if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }
        return;
    }
    if (key == GLFW_KEY_ESCAPE) {
        self->console_.cancel();
        self->setConsoleActive(false);
    } else if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) {
        self->console_.submit();
        self->setConsoleActive(false);
    } else if (key == GLFW_KEY_BACKSPACE) {
        self->console_.backspace();
    } else if (key == GLFW_KEY_UP && action == GLFW_PRESS) {
        self->console_.historyPrevious();
    } else if (key == GLFW_KEY_DOWN && action == GLFW_PRESS) {
        self->console_.historyNext();
    }
}

} // namespace eager
