#include "visibility.hpp"

#include <algorithm>
#include <cmath>

namespace eager {

VisibilityCuller::VisibilityCuller(const Mat4& matrix, Vec3 cameraPosition, float maximumDistance)
    : cameraPosition_(cameraPosition), maximumDistanceSquared_(maximumDistance * maximumDistance) {
    const auto& m = matrix.values;
    planes_ = {{
        {m[3] + m[0], m[7] + m[4], m[11] + m[8], m[15] + m[12]},
        {m[3] - m[0], m[7] - m[4], m[11] - m[8], m[15] - m[12]},
        {m[3] + m[1], m[7] + m[5], m[11] + m[9], m[15] + m[13]},
        {m[3] - m[1], m[7] - m[5], m[11] - m[9], m[15] - m[13]},
        // Vulkan's near clip plane is z >= 0, so it is row 2 rather than row 3 + row 2.
        {m[2], m[6], m[10], m[14]},
        {m[3] - m[2], m[7] - m[6], m[11] - m[10], m[15] - m[14]},
    }};
    for (Plane& plane : planes_) {
        const float magnitude = std::sqrt(plane.x * plane.x + plane.y * plane.y + plane.z * plane.z);
        if (magnitude > 0.000001F) {
            plane.x /= magnitude;
            plane.y /= magnitude;
            plane.z /= magnitude;
            plane.distance /= magnitude;
        }
    }
}

bool VisibilityCuller::intersectsFrustum(const AxisAlignedBox& bounds) const {
    for (const Plane& plane : planes_) {
        const Vec3 positive{
            plane.x >= 0.0F ? bounds.maximum.x : bounds.minimum.x,
            plane.y >= 0.0F ? bounds.maximum.y : bounds.minimum.y,
            plane.z >= 0.0F ? bounds.maximum.z : bounds.minimum.z,
        };
        if (plane.x * positive.x + plane.y * positive.y + plane.z * positive.z + plane.distance < 0.0F) {
            return false;
        }
    }
    return true;
}

CullResult VisibilityCuller::classify(const AxisAlignedBox& bounds) const {
    const float dx = std::max({bounds.minimum.x - cameraPosition_.x, 0.0F,
                               cameraPosition_.x - bounds.maximum.x});
    const float dy = std::max({bounds.minimum.y - cameraPosition_.y, 0.0F,
                               cameraPosition_.y - bounds.maximum.y});
    const float dz = std::max({bounds.minimum.z - cameraPosition_.z, 0.0F,
                               cameraPosition_.z - bounds.maximum.z});
    if (dx * dx + dy * dy + dz * dz > maximumDistanceSquared_) {
        return CullResult::distance;
    }
    return intersectsFrustum(bounds) ? CullResult::visible : CullResult::frustum;
}

} // namespace eager
