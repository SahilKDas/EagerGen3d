#include "weather.hpp"

#include <algorithm>
#include <cmath>

namespace eager {
namespace {

float mix(float from, float to, float amount) { return from + (to - from) * amount; }

WeatherRenderState interpolate(const WeatherRenderState& from, const WeatherRenderState& to, float amount) {
    return {
        .rainIntensity = mix(from.rainIntensity, to.rainIntensity, amount),
        .snowIntensity = mix(from.snowIntensity, to.snowIntensity, amount),
        .fogIntensity = mix(from.fogIntensity, to.fogIntensity, amount),
        .windIntensity = mix(from.windIntensity, to.windIntensity, amount),
        .darkness = mix(from.darkness, to.darkness, amount),
        .stormIntensity = mix(from.stormIntensity, to.stormIntensity, amount),
        .lightning = 0.0F,
    };
}

} // namespace

std::string_view weatherName(WeatherType type) {
    switch (type) {
    case WeatherType::clear: return "clear";
    case WeatherType::rain: return "rain";
    case WeatherType::snow: return "snow";
    case WeatherType::storm: return "storm";
    case WeatherType::fog: return "fog";
    }
    return "unknown";
}

WeatherSystem::WeatherSystem(std::uint32_t seed, double startTime)
    : seed_(seed), transitionStartedAt_(startTime), nextAutomaticChange_(startTime + 60.0) {
    state_ = preset(WeatherType::clear);
    transitionFrom_ = state_;
}

WeatherRenderState WeatherSystem::preset(WeatherType type) {
    switch (type) {
    case WeatherType::clear: return {.windIntensity = 0.08F};
    case WeatherType::rain:
        return {.rainIntensity = 0.74F, .fogIntensity = 0.32F, .windIntensity = 0.46F,
                .darkness = 0.22F};
    case WeatherType::snow:
        return {.snowIntensity = 0.82F, .fogIntensity = 0.28F, .windIntensity = 0.27F,
                .darkness = 0.12F};
    case WeatherType::storm:
        return {.rainIntensity = 1.0F, .fogIntensity = 0.56F, .windIntensity = 1.0F,
                .darkness = 0.52F, .stormIntensity = 1.0F};
    case WeatherType::fog:
        return {.fogIntensity = 1.0F, .windIntensity = 0.04F, .darkness = 0.18F};
    }
    return {};
}

std::uint32_t WeatherSystem::randomValue(std::uint32_t salt) const {
    std::uint32_t value = seed_ ^ (cycleIndex_ * 0x9E3779B9U) ^ (salt * 0x85EBCA6BU);
    value ^= value >> 16U;
    value *= 0x7FEB352DU;
    value ^= value >> 15U;
    value *= 0x846CA68BU;
    return value ^ (value >> 16U);
}

WeatherType WeatherSystem::chooseAutomaticWeather(Biome biome) {
    const std::uint32_t roll = randomValue(0xA170U) % 100U;
    switch (biome) {
    case Biome::desert:
        return roll < 70U ? WeatherType::clear
             : roll < 95U ? WeatherType::fog
             : roll < 98U ? WeatherType::storm : WeatherType::rain;
    case Biome::tundra:
    case Biome::alpine:
        return roll < 45U ? WeatherType::snow
             : roll < 75U ? WeatherType::clear
             : roll < 90U ? WeatherType::fog
             : roll < 95U ? WeatherType::storm : WeatherType::rain;
    case Biome::forest:
        return roll < 40U ? WeatherType::rain
             : roll < 65U ? WeatherType::clear
             : roll < 80U ? WeatherType::fog
             : roll < 90U ? WeatherType::storm : WeatherType::snow;
    case Biome::plains:
        return roll < 35U ? WeatherType::clear
             : roll < 65U ? WeatherType::rain
             : roll < 80U ? WeatherType::fog
             : roll < 90U ? WeatherType::storm : WeatherType::snow;
    }
    return WeatherType::clear;
}

void WeatherSystem::beginTransition(WeatherType type, double currentTime) {
    transitionFrom_ = state_;
    targetWeather_ = type;
    transitionStartedAt_ = currentTime;
    if (type == WeatherType::storm) {
        nextLightning_ = currentTime + 4.0 + static_cast<double>(randomValue(0x117EU) % 801U) / 100.0;
    }
}

void WeatherSystem::scheduleAutomaticWeather(double currentTime, Biome biome) {
    ++cycleIndex_;
    beginTransition(chooseAutomaticWeather(biome), currentTime);
    nextAutomaticChange_ = currentTime + 120.0 + static_cast<double>(randomValue(0xD0A7U) % 181U);
}

void WeatherSystem::setManual(WeatherType type, double currentTime) {
    mode_ = WeatherMode::manual;
    beginTransition(type, currentTime);
}

void WeatherSystem::setAutomatic(double currentTime, Biome cameraBiome) {
    mode_ = WeatherMode::automatic;
    scheduleAutomaticWeather(currentTime, cameraBiome);
}

void WeatherSystem::update(double currentTime, float, Biome cameraBiome) {
    if (mode_ == WeatherMode::automatic && currentTime >= nextAutomaticChange_) {
        scheduleAutomaticWeather(currentTime, cameraBiome);
    }
    const float linearProgress = std::clamp(
        static_cast<float>((currentTime - transitionStartedAt_) / transitionSeconds), 0.0F, 1.0F);
    const float smoothProgress = linearProgress * linearProgress * (3.0F - 2.0F * linearProgress);
    state_ = interpolate(transitionFrom_, preset(targetWeather_), smoothProgress);

    if (targetWeather_ == WeatherType::storm && currentTime >= nextLightning_) {
        lightningStartedAt_ = currentTime;
        ++lightningIndex_;
        nextLightning_ = currentTime + 4.0 +
                         static_cast<double>(randomValue(0x117EU + lightningIndex_) % 801U) / 100.0;
    }
    const double flashAge = currentTime - lightningStartedAt_;
    if (flashAge >= 0.0 && flashAge < 0.42) {
        const float envelope = 1.0F - static_cast<float>(flashAge / 0.42);
        const float doubleFlash = std::sin(static_cast<float>(flashAge) * 46.0F) > -0.15F ? 1.0F : 0.35F;
        state_.lightning = envelope * doubleFlash * state_.stormIntensity;
    } else {
        state_.lightning = 0.0F;
    }
}

WeatherRenderState WeatherSystem::renderState() const {
    return state_;
}

} // namespace eager
