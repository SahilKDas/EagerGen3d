#pragma once

#include "noise.hpp"
#include "voxel.hpp"

#include <cstdint>

namespace eager {

class TerrainGenerator {
public:
    explicit TerrainGenerator(std::uint32_t seed = 0xE43A9B17U) : noise_(seed) {}

    void populate(Chunk& chunk) const;
    [[nodiscard]] int surfaceHeight(int worldX, int worldZ) const;

private:
    SimplexNoise noise_;
};

} // namespace eager

