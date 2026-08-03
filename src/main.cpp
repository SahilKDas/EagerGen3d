#include "camera.hpp"
#include "renderer.hpp"
#include "window.hpp"
#include "world.hpp"
#include "weather.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    try {
        std::uint32_t seed = 0xE43A9B17U;
        bool captureMouse = true;
        int renderDistance = 20;
        for (int argument = 1; argument < argc; ++argument) {
            const std::string value(argv[argument]);
            if (value == "--no-capture") {
                captureMouse = false;
            } else if (value == "--render-distance") {
                if (++argument >= argc) {
                    throw std::invalid_argument("--render-distance requires a chunk count");
                }
                renderDistance = std::stoi(argv[argument]);
            } else if (value.starts_with("--render-distance=")) {
                renderDistance = std::stoi(value.substr(std::string("--render-distance=").size()));
            } else {
                seed = static_cast<std::uint32_t>(std::stoul(value));
            }
        }

        eager::Window window(1280, 720, "EagerGen3D - Procedural Voxel Caves", captureMouse);
        eager::Renderer renderer(window.handle());
        eager::World world(seed, renderDistance);
        eager::WeatherSystem weather(seed, glfwGetTime());
        const float spawnY = static_cast<float>(std::min(world.surfaceHeightAt(0, 0) + 28,
                                                        eager::chunkSizeY - 8));
        eager::Camera camera({0.0F, spawnY, 0.0F});

        using Clock = std::chrono::steady_clock;
        auto previousTime = Clock::now();
        auto titleSampleTime = previousTime;
        std::uint32_t titleFrameCount{};
        std::uint32_t streamingPhase{};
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

            const double applicationTime = glfwGetTime();
            const eager::Biome cameraBiome = world.biomeAt(static_cast<int>(std::floor(camera.position().x)),
                                                           static_cast<int>(std::floor(camera.position().z)));
            weather.update(applicationTime, deltaSeconds, cameraBiome);
            eager::CommandConsole& console = window.console();
            if (console.hasSubmission()) {
                const eager::ParsedCommand command = eager::parseCommand(console.submission());
                if (!command.valid()) {
                    console.setFeedback(command.error, applicationTime + 5.0);
                } else if (command.kind == eager::CommandKind::help) {
                    console.setFeedback("Commands: /weather <clear|rain|snow|storm|fog|auto>, /help",
                                        applicationTime + 5.0);
                } else if (command.weather == eager::WeatherCommand::query) {
                    std::string message = "Weather: ";
                    message += eager::weatherName(weather.targetWeather());
                    message += weather.mode() == eager::WeatherMode::automatic ? " (auto)" : " (manual)";
                    console.setFeedback(message, applicationTime + 5.0);
                } else if (command.weather == eager::WeatherCommand::automatic) {
                    weather.setAutomatic(applicationTime, cameraBiome);
                    console.setFeedback("Automatic weather enabled.", applicationTime + 5.0);
                } else {
                    eager::WeatherType requested = eager::WeatherType::clear;
                    switch (command.weather) {
                    case eager::WeatherCommand::rain: requested = eager::WeatherType::rain; break;
                    case eager::WeatherCommand::snow: requested = eager::WeatherType::snow; break;
                    case eager::WeatherCommand::storm: requested = eager::WeatherType::storm; break;
                    case eager::WeatherCommand::fog: requested = eager::WeatherType::fog; break;
                    default: break;
                    }
                    weather.setManual(requested, applicationTime);
                    std::string message = "Weather set to ";
                    message += eager::weatherName(requested);
                    message += '.';
                    console.setFeedback(message, applicationTime + 5.0);
                }
                console.clearSubmission();
            }

            // Alternate the two CPU-heavy streaming stages so neither frame performs both.
            // Near-first queues still fill useful terrain before distant chunks.
            const bool generationFrame = (streamingPhase++ & 1U) == 0U;
            world.update(camera.position(), generationFrame ? 1 : 0);
            renderer.updateMeshes(world, camera.position(), generationFrame ? 0 : 1);
            renderer.render(world, camera, weather.renderState(), window.console(),
                            input.framebufferWidth, input.framebufferHeight);
            ++titleFrameCount;
            const float titleSeconds = std::chrono::duration<float>(now - titleSampleTime).count();
            if (titleSeconds >= 1.0F) {
                const auto& visibility = renderer.visibilityStats();
                std::array<char, 192> title{};
                std::snprintf(title.data(), title.size(),
                              "EagerGen3D Vulkan | %.0f FPS | chunks %zu/%zu | visible %zu | mesh %.1f MiB | swap %llu",
                              static_cast<double>(titleFrameCount) / titleSeconds,
                              renderer.meshCount(), world.chunks().size(), visibility.visibleChunks,
                              static_cast<double>(renderer.gpuMeshBytes()) / (1024.0 * 1024.0),
                              static_cast<unsigned long long>(renderer.swapchainRecreationCount()));
                window.setTitle(title.data());
                titleFrameCount = 0;
                titleSampleTime = now;
            }
        }
    } catch (const std::exception& exception) {
        std::cerr << "EagerGen3D fatal error: " << exception.what() << '\n';
        return 1;
    }
    return 0;
}
