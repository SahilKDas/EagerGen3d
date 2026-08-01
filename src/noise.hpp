#pragma once

#include <array>
#include <cstdint>

namespace eager {

class SimplexNoise {
public:
    explicit SimplexNoise(std::uint32_t seed = 0xE43A9B17U);

    [[nodiscard]] float sample2D(float x, float y) const;
    [[nodiscard]] float sample3D(float x, float y, float z) const;
    [[nodiscard]] float fbm2D(float x, float y, int octaves, float lacunarity = 2.0F,
                              float persistence = 0.5F) const;
    [[nodiscard]] float fbm3D(float x, float y, float z, int octaves, float lacunarity = 2.0F,
                              float persistence = 0.5F) const;

private:
    std::array<std::uint8_t, 512> permutation_{};
};

} // namespace eager

