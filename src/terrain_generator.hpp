#pragma once

#include "noise.hpp"
#include "voxel.hpp"

#include <cstdint>

namespace eager {

enum class Biome : std::uint8_t {
    plains,
    forest,
    desert,
    tundra,
    alpine,
};

enum class CaveBiome : std::uint8_t {
    limestone,
    lush,
    crystal,
    volcanic,
};

class TerrainGenerator {
public:
    static constexpr int seaLevel = 52;

    explicit TerrainGenerator(std::uint32_t seed = 0xE43A9B17U) : noise_(seed), seed_(seed) {}

    void populate(Chunk& chunk) const;
    [[nodiscard]] int surfaceHeight(int worldX, int worldZ) const;
    [[nodiscard]] float surfaceHeightValue(int worldX, int worldZ) const;
    [[nodiscard]] Biome biomeAt(int worldX, int worldZ) const;
    [[nodiscard]] CaveBiome caveBiomeAt(int worldX, int y, int worldZ) const;
    [[nodiscard]] float mountainFactor(int worldX, int worldZ) const;
    [[nodiscard]] float erosionAt(int worldX, int worldZ) const;
    [[nodiscard]] int caveOpeningDepthAt(int worldX, int worldZ) const;

private:
    [[nodiscard]] std::uint32_t hash2D(int worldX, int worldZ, std::uint32_t salt) const;
    [[nodiscard]] float erosionAmount(int worldX, int worldZ, float mountain) const;
    [[nodiscard]] bool shouldCarveCave(int worldX, int y, int worldZ, int height,
                                      int openingDepth) const;
    [[nodiscard]] Block surfaceMaterial(Biome biome, int height, int slope) const;
    void placeVegetation(Chunk& chunk) const;
    void placeStructures(Chunk& chunk) const;
    void setWorldBlock(Chunk& chunk, int worldX, int y, int worldZ, Block block,
                       bool replaceOnlyAir = false) const;

    SimplexNoise noise_;
    std::uint32_t seed_;
};

} // namespace eager
