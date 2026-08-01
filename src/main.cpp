#include "camera.hpp"

#include <iostream>

int main() {
    const eager::Camera camera;
    std::cout << "EagerGen3D core initialized at camera height " << camera.position().y << "\n";
    return 0;
}

