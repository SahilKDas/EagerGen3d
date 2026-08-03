#include "noise.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace eager {
namespace {

constexpr std::array<std::array<int, 3>, 12> gradients{{
    {{1, 1, 0}}, {{-1, 1, 0}}, {{1, -1, 0}}, {{-1, -1, 0}},
    {{1, 0, 1}}, {{-1, 0, 1}}, {{1, 0, -1}}, {{-1, 0, -1}},
    {{0, 1, 1}}, {{0, -1, 1}}, {{0, 1, -1}}, {{0, -1, -1}},
}};

constexpr float dot2(const std::array<int, 3>& gradient, float x, float y) {
    return static_cast<float>(gradient[0]) * x + static_cast<float>(gradient[1]) * y;
}

constexpr float dot3(const std::array<int, 3>& gradient, float x, float y, float z) {
    return static_cast<float>(gradient[0]) * x + static_cast<float>(gradient[1]) * y +
           static_cast<float>(gradient[2]) * z;
}

std::uint32_t nextRandom(std::uint32_t& state) {
    state ^= state << 13U;
    state ^= state >> 17U;
    state ^= state << 5U;
    return state;
}

} // namespace

SimplexNoise::SimplexNoise(std::uint32_t seed) {
    std::array<std::uint8_t, 256> values{};
    std::iota(values.begin(), values.end(), std::uint8_t{0});
    std::uint32_t state = seed == 0 ? 0xA341316CU : seed;
    for (int i = 255; i > 0; --i) {
        const int swapIndex = static_cast<int>(nextRandom(state) % static_cast<std::uint32_t>(i + 1));
        std::swap(values[static_cast<std::size_t>(i)], values[static_cast<std::size_t>(swapIndex)]);
    }
    for (std::size_t i = 0; i < permutation_.size(); ++i) {
        permutation_[i] = values[i & 255U];
    }
}

float SimplexNoise::sample2D(float x, float y) const {
    constexpr float f2 = 0.3660254037844386F;
    constexpr float g2 = 0.2113248654051871F;
    const float skew = (x + y) * f2;
    const int i = static_cast<int>(std::floor(x + skew));
    const int j = static_cast<int>(std::floor(y + skew));
    const float unskew = static_cast<float>(i + j) * g2;
    const float x0 = x - (static_cast<float>(i) - unskew);
    const float y0 = y - (static_cast<float>(j) - unskew);
    const int i1 = x0 > y0 ? 1 : 0;
    const int j1 = x0 > y0 ? 0 : 1;
    const float x1 = x0 - static_cast<float>(i1) + g2;
    const float y1 = y0 - static_cast<float>(j1) + g2;
    const float x2 = x0 - 1.0F + 2.0F * g2;
    const float y2 = y0 - 1.0F + 2.0F * g2;

    const int ii = i & 255;
    const int jj = j & 255;
    const int gi0 = permutation_[ii + permutation_[jj]] % 12;
    const int gi1 = permutation_[ii + i1 + permutation_[jj + j1]] % 12;
    const int gi2 = permutation_[ii + 1 + permutation_[jj + 1]] % 12;

    auto contribution = [](float px, float py, int gradient) {
        float attenuation = 0.5F - px * px - py * py;
        if (attenuation <= 0.0F) {
            return 0.0F;
        }
        attenuation *= attenuation;
        return attenuation * attenuation * dot2(gradients[static_cast<std::size_t>(gradient)], px, py);
    };
    return 70.0F * (contribution(x0, y0, gi0) + contribution(x1, y1, gi1) +
                    contribution(x2, y2, gi2));
}

float SimplexNoise::sample3D(float x, float y, float z) const {
    constexpr float f3 = 1.0F / 3.0F;
    constexpr float g3 = 1.0F / 6.0F;
    const float skew = (x + y + z) * f3;
    const int i = static_cast<int>(std::floor(x + skew));
    const int j = static_cast<int>(std::floor(y + skew));
    const int k = static_cast<int>(std::floor(z + skew));
    const float unskew = static_cast<float>(i + j + k) * g3;
    const float x0 = x - (static_cast<float>(i) - unskew);
    const float y0 = y - (static_cast<float>(j) - unskew);
    const float z0 = z - (static_cast<float>(k) - unskew);

    int i1{}, j1{}, k1{}, i2{}, j2{}, k2{};
    if (x0 >= y0) {
        if (y0 >= z0) { i1 = 1; i2 = 1; j2 = 1; }
        else if (x0 >= z0) { i1 = 1; i2 = 1; k2 = 1; }
        else { k1 = 1; i2 = 1; k2 = 1; }
    } else {
        if (y0 < z0) { k1 = 1; j2 = 1; k2 = 1; }
        else if (x0 < z0) { j1 = 1; j2 = 1; k2 = 1; }
        else { j1 = 1; i2 = 1; j2 = 1; }
    }

    const float x1 = x0 - static_cast<float>(i1) + g3;
    const float y1 = y0 - static_cast<float>(j1) + g3;
    const float z1 = z0 - static_cast<float>(k1) + g3;
    const float x2 = x0 - static_cast<float>(i2) + 2.0F * g3;
    const float y2 = y0 - static_cast<float>(j2) + 2.0F * g3;
    const float z2 = z0 - static_cast<float>(k2) + 2.0F * g3;
    const float x3 = x0 - 1.0F + 3.0F * g3;
    const float y3 = y0 - 1.0F + 3.0F * g3;
    const float z3 = z0 - 1.0F + 3.0F * g3;

    const int ii = i & 255;
    const int jj = j & 255;
    const int kk = k & 255;
    auto gradientAt = [&](int ox, int oy, int oz) {
        return permutation_[ii + ox + permutation_[jj + oy + permutation_[kk + oz]]] % 12;
    };
    auto contribution = [](float px, float py, float pz, int gradient) {
        float attenuation = 0.6F - px * px - py * py - pz * pz;
        if (attenuation <= 0.0F) {
            return 0.0F;
        }
        attenuation *= attenuation;
        return attenuation * attenuation *
               dot3(gradients[static_cast<std::size_t>(gradient)], px, py, pz);
    };

    return 32.0F * (contribution(x0, y0, z0, gradientAt(0, 0, 0)) +
                    contribution(x1, y1, z1, gradientAt(i1, j1, k1)) +
                    contribution(x2, y2, z2, gradientAt(i2, j2, k2)) +
                    contribution(x3, y3, z3, gradientAt(1, 1, 1)));
}

float SimplexNoise::fbm2D(float x, float y, int octaves, float lacunarity, float persistence) const {
    float value = 0.0F;
    float amplitude = 1.0F;
    float totalAmplitude = 0.0F;
    for (int octave = 0; octave < octaves; ++octave) {
        value += sample2D(x, y) * amplitude;
        totalAmplitude += amplitude;
        x *= lacunarity;
        y *= lacunarity;
        amplitude *= persistence;
    }
    return totalAmplitude > 0.0F ? value / totalAmplitude : 0.0F;
}

float SimplexNoise::fbm3D(float x, float y, float z, int octaves, float lacunarity,
                          float persistence) const {
    float value = 0.0F;
    float amplitude = 1.0F;
    float totalAmplitude = 0.0F;
    for (int octave = 0; octave < octaves; ++octave) {
        value += sample3D(x, y, z) * amplitude;
        totalAmplitude += amplitude;
        x *= lacunarity;
        y *= lacunarity;
        z *= lacunarity;
        amplitude *= persistence;
    }
    return totalAmplitude > 0.0F ? value / totalAmplitude : 0.0F;
}

} // namespace eager

