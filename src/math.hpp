#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace eager {

inline constexpr float pi = 3.14159265358979323846F;

struct Vec3 {
    float x{};
    float y{};
    float z{};

    constexpr Vec3 operator+(const Vec3& rhs) const { return {x + rhs.x, y + rhs.y, z + rhs.z}; }
    constexpr Vec3 operator-(const Vec3& rhs) const { return {x - rhs.x, y - rhs.y, z - rhs.z}; }
    constexpr Vec3 operator*(float scalar) const { return {x * scalar, y * scalar, z * scalar}; }
    constexpr Vec3& operator+=(const Vec3& rhs) {
        x += rhs.x;
        y += rhs.y;
        z += rhs.z;
        return *this;
    }
};

inline constexpr float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline constexpr Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

inline float length(const Vec3& value) { return std::sqrt(dot(value, value)); }

inline Vec3 normalize(const Vec3& value) {
    const float magnitude = length(value);
    return magnitude > 0.000001F ? value * (1.0F / magnitude) : Vec3{};
}

struct Mat4 {
    // Column-major, matching OpenGL's default matrix layout.
    std::array<float, 16> values{};

    static constexpr Mat4 identity() {
        return {{{1, 0, 0, 0,
                  0, 1, 0, 0,
                  0, 0, 1, 0,
                  0, 0, 0, 1}}};
    }

    const float* data() const { return values.data(); }
};

inline Mat4 operator*(const Mat4& lhs, const Mat4& rhs) {
    Mat4 result{};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0F;
            for (int k = 0; k < 4; ++k) {
                sum += lhs.values[k * 4 + row] * rhs.values[column * 4 + k];
            }
            result.values[column * 4 + row] = sum;
        }
    }
    return result;
}

inline Mat4 perspective(float verticalFovRadians, float aspect, float nearPlane, float farPlane) {
    const float scale = 1.0F / std::tan(verticalFovRadians * 0.5F);
    Mat4 result{};
    result.values[0] = scale / aspect;
    result.values[5] = scale;
    // Vulkan's normalized device depth is [0, 1]. A negative-height viewport preserves
    // the existing bottom-left world/UI convention without changing camera handedness.
    result.values[10] = farPlane / (nearPlane - farPlane);
    result.values[11] = -1.0F;
    result.values[14] = (farPlane * nearPlane) / (nearPlane - farPlane);
    return result;
}

inline Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& worldUp) {
    const Vec3 forward = normalize(target - eye);
    const Vec3 right = normalize(cross(forward, worldUp));
    const Vec3 up = cross(right, forward);

    Mat4 result = Mat4::identity();
    result.values[0] = right.x;
    result.values[1] = up.x;
    result.values[2] = -forward.x;
    result.values[4] = right.y;
    result.values[5] = up.y;
    result.values[6] = -forward.y;
    result.values[8] = right.z;
    result.values[9] = up.z;
    result.values[10] = -forward.z;
    result.values[12] = -dot(right, eye);
    result.values[13] = -dot(up, eye);
    result.values[14] = dot(forward, eye);
    return result;
}

inline float radians(float degrees) { return degrees * (pi / 180.0F); }

} // namespace eager
