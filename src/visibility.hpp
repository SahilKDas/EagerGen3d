#pragma once

#include "math.hpp"

#include <array>

namespace eager {

struct AxisAlignedBox {
    Vec3 minimum;
    Vec3 maximum;
};

enum class CullResult {
    visible,
    distance,
    frustum,
};

// Generic AABB culler used by terrain now and suitable for future entity bounds.
class VisibilityCuller {
public:
    VisibilityCuller(const Mat4& viewProjection, Vec3 cameraPosition, float maximumDistance);

    [[nodiscard]] CullResult classify(const AxisAlignedBox& bounds) const;

private:
    struct Plane {
        float x{};
        float y{};
        float z{};
        float distance{};
    };

    [[nodiscard]] bool intersectsFrustum(const AxisAlignedBox& bounds) const;

    std::array<Plane, 6> planes_{};
    Vec3 cameraPosition_;
    float maximumDistanceSquared_{};
};

} // namespace eager
