#include "camera.hpp"
#include "renderer.hpp"
#include "window.hpp"
#include "world.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    try {
        std::uint32_t seed = 0xE43A9B17U;
        bool captureMouse = true;
        for (int argument = 1; argument < argc; ++argument) {
            const std::string value(argv[argument]);
            if (value == "--no-capture") {
                captureMouse = false;
            } else {
                seed = static_cast<std::uint32_t>(std::stoul(value));
            }
        }

        eager::Window window(1280, 720, "EagerGen3D - Procedural Voxel Caves", captureMouse);
        eager::Renderer renderer;
        eager::World world(seed, 4);
        const float spawnY = static_cast<float>(std::min(world.surfaceHeightAt(0, 0) + 28,
                                                        eager::chunkSizeY - 8));
        eager::Camera camera({0.0F, spawnY, 0.0F});

        using Clock = std::chrono::steady_clock;
        auto previousTime = Clock::now();
        while (true) {
            const eager::InputFrame input = window.pollInput();
            if (input.closeRequested) {
                break;
            }

            const auto now = Clock::now();
            const float deltaSeconds = std::clamp(
                std::chrono::duration<float>(now - previousTime).count(), 0.0F, 0.05F);
            previousTime = now;

            camera.rotate(input.mouseDeltaX, input.mouseDeltaY);
            camera.move(input.movement, deltaSeconds);

            // Fixed per-frame budgets avoid long stalls while crossing chunk boundaries.
            world.update(camera.position(), 1);
            renderer.updateMeshes(world, 2);
            renderer.render(world, camera, input.framebufferWidth, input.framebufferHeight);
            window.swapBuffers();
        }
    } catch (const std::exception& exception) {
        std::cerr << "EagerGen3D fatal error: " << exception.what() << '\n';
        return 1;
    }
    return 0;
}
