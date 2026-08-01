#include "camera.hpp"

#include <algorithm>

namespace eager {

Camera::Camera(Vec3 position) : position_(position) {}

void Camera::rotate(float mouseDeltaX, float mouseDeltaY) {
    yawDegrees_ += mouseDeltaX * mouseSensitivity_;
    pitchDegrees_ = std::clamp(pitchDegrees_ + mouseDeltaY * mouseSensitivity_, -89.0F, 89.0F);
}

void Camera::move(const MovementInput& input, float deltaSeconds) {
    Vec3 horizontalForward = normalize(Vec3{forward().x, 0.0F, forward().z});
    Vec3 displacement = horizontalForward * input.forward + right() * input.right;
    displacement.y += input.vertical;
    if (length(displacement) > 1.0F) {
        displacement = normalize(displacement);
    }
    const float sprintMultiplier = input.sprint ? 3.0F : 1.0F;
    position_ += displacement * (movementSpeed_ * sprintMultiplier * deltaSeconds);
}

Vec3 Camera::forward() const {
    const float yawRadians = radians(yawDegrees_);
    const float pitchRadians = radians(pitchDegrees_);
    return normalize({std::cos(yawRadians) * std::cos(pitchRadians),
                      std::sin(pitchRadians),
                      std::sin(yawRadians) * std::cos(pitchRadians)});
}

Vec3 Camera::right() const { return normalize(cross(forward(), {0.0F, 1.0F, 0.0F})); }

Mat4 Camera::viewMatrix() const { return lookAt(position_, position_ + forward(), {0.0F, 1.0F, 0.0F}); }

Mat4 Camera::projectionMatrix(float aspectRatio) const {
    return perspective(radians(fieldOfViewDegrees_), aspectRatio, 0.1F, 640.0F);
}

} // namespace eager

