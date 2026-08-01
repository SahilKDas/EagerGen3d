#include "camera.hpp"
#include "math.hpp"

#include <cassert>
#include <cmath>

namespace {
bool nearlyEqual(float a, float b, float tolerance = 0.0001F) {
    return std::abs(a - b) <= tolerance;
}
}

int main() {
    using namespace eager;
    assert(nearlyEqual(length(Vec3{3.0F, 4.0F, 0.0F}), 5.0F));
    assert(nearlyEqual(dot(Vec3{1, 0, 0}, Vec3{0, 1, 0}), 0.0F));

    Camera camera({0.0F, 0.0F, 0.0F});
    camera.rotate(0.0F, 2000.0F);
    assert(nearlyEqual(camera.pitch(), 89.0F));
    camera.move(MovementInput{.forward = 1.0F}, 1.0F);
    assert(nearlyEqual(length(camera.position()), 22.0F));

    const Mat4 identity = Mat4::identity();
    const Mat4 combined = identity * identity;
    assert(combined.values == identity.values);
    return 0;
}
