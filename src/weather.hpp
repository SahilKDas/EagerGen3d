#pragma once

#include "terrain_generator.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace eager {

enum class WeatherType : std::uint8_t {
    clear,
    rain,
    snow,
    storm,
    fog,
};

enum class WeatherMode : std::uint8_t {
    manual,
    automatic,
};

struct WeatherRenderState {
    float rainIntensity{};
    float snowIntensity{};
    float fogIntensity{};
    float windIntensity{};
    float darkness{};
    float stormIntensity{};
    float lightning{};
};

[[nodiscard]] std::string_view weatherName(WeatherType type);

class WeatherSystem {
public:
    static constexpr float transitionSeconds = 2.5F;
    static constexpr std::size_t rainParticleCapacity = 2'048;
    static constexpr std::size_t snowParticleCapacity = 3'072;
    static constexpr std::size_t stormParticleCapacity = 4'096;

    explicit WeatherSystem(std::uint32_t seed, double startTime = 0.0);

    void update(double currentTime, float deltaSeconds, Biome cameraBiome);
    void setManual(WeatherType type, double currentTime);
    void setAutomatic(double currentTime, Biome cameraBiome);

    [[nodiscard]] WeatherMode mode() const { return mode_; }
    [[nodiscard]] WeatherType targetWeather() const { return targetWeather_; }
    [[nodiscard]] WeatherRenderState renderState() const;

private:
    [[nodiscard]] static WeatherRenderState preset(WeatherType type);
    [[nodiscard]] std::uint32_t randomValue(std::uint32_t salt) const;
    [[nodiscard]] WeatherType chooseAutomaticWeather(Biome biome);
    void scheduleAutomaticWeather(double currentTime, Biome biome);
    void beginTransition(WeatherType type, double currentTime);

    std::uint32_t seed_{};
    std::uint32_t cycleIndex_{};
    std::uint32_t lightningIndex_{};
    WeatherMode mode_{WeatherMode::automatic};
    WeatherType targetWeather_{WeatherType::clear};
    WeatherRenderState transitionFrom_{};
    WeatherRenderState state_{};
    double transitionStartedAt_{};
    double nextAutomaticChange_{};
    double nextLightning_{};
    double lightningStartedAt_{-100.0};
};

} // namespace eager
