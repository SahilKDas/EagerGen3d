#pragma once

#include "math.hpp"

namespace eager {

struct MovementInput {
    float forward{};
    float right{};
    float vertical{};
    bool sprint{};
};

class Camera {
public:
    explicit Camera(Vec3 position = {0.0F, 86.0F, 0.0F});

    void rotate(float mouseDeltaX, float mouseDeltaY);
    void move(const MovementInput& input, float deltaSeconds);

    [[nodiscard]] Mat4 viewMatrix() const;
    [[nodiscard]] Mat4 projectionMatrix(float aspectRatio) const;
    [[nodiscard]] Vec3 forward() const;
    [[nodiscard]] Vec3 right() const;

    [[nodiscard]] const Vec3& position() const { return position_; }
    [[nodiscard]] float yaw() const { return yawDegrees_; }
    [[nodiscard]] float pitch() const { return pitchDegrees_; }

private:
    Vec3 position_;
    float yawDegrees_{-90.0F};
    float pitchDegrees_{-18.0F};
    float movementSpeed_{22.0F};
    float mouseSensitivity_{0.10F};
    float fieldOfViewDegrees_{70.0F};
};

} // namespace eager

