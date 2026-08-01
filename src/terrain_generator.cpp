#include "terrain_generator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace eager {

Biome TerrainGenerator::biomeAt(int worldX, int worldZ) const {
    const float x = static_cast<float>(worldX);
    const float z = static_cast<float>(worldZ);
    const float temperature = noise_.fbm2D(x * 0.0024F + 17.3F, z * 0.0024F - 9.1F, 3);
    const float moisture = noise_.fbm2D(x * 0.0031F - 31.7F, z * 0.0031F + 12.8F, 3);
    if (temperature < -0.24F) {
        return Biome::tundra;
    }
    if (temperature > 0.18F && moisture < 0.02F) {
        return Biome::desert;
    }
    if (moisture > 0.10F) {
        return Biome::forest;
    }
    return Biome::plains;
}

int TerrainGenerator::surfaceHeight(int worldX, int worldZ) const {
    const float x = static_cast<float>(worldX);
    const float z = static_cast<float>(worldZ);
    const float continental = noise_.fbm2D(x * 0.0045F, z * 0.0045F, 4, 2.0F, 0.52F);
    const float hills = noise_.fbm2D(x * 0.015F, z * 0.015F, 4, 2.05F, 0.48F);
    const float detail = noise_.sample2D(x * 0.055F, z * 0.055F);
    float biomeOffset = 0.0F;
    const Biome biome = biomeAt(worldX, worldZ);
    if (biome == Biome::desert) {
        biomeOffset = -2.0F;
    } else if (biome == Biome::tundra) {
        biomeOffset = 3.0F;
    }
    const int height = static_cast<int>(std::round(55.0F + continental * 22.0F + hills * 11.0F +
                                                   detail * 2.0F + biomeOffset));
    return std::clamp(height, 12, chunkSizeY - 10);
}

std::uint32_t TerrainGenerator::hash2D(int worldX, int worldZ, std::uint32_t salt) const {
    std::uint64_t value = static_cast<std::uint32_t>(worldX);
    value = (value << 32U) | static_cast<std::uint32_t>(worldZ);
    value ^= static_cast<std::uint64_t>(seed_) * 0x9E3779B97F4A7C15ULL;
    value ^= static_cast<std::uint64_t>(salt) * 0xD6E8FEB86659FD93ULL;
    value ^= value >> 30U;
    value *= 0xBF58476D1CE4E5B9ULL;
    value ^= value >> 27U;
    value *= 0x94D049BB133111EBULL;
    return static_cast<std::uint32_t>(value ^ (value >> 31U));
}

Block TerrainGenerator::surfaceMaterial(Biome biome, int height) const {
    if (height <= seaLevel + 1 || biome == Biome::desert) {
        return Block::sand;
    }
    if (biome == Biome::tundra) {
        return Block::snow;
    }
    return Block::grass;
}

void TerrainGenerator::setWorldBlock(Chunk& chunk, int worldX, int y, int worldZ, Block block,
                                     bool replaceOnlyAir) const {
    if (y < 0 || y >= chunkSizeY) {
        return;
    }
    const ChunkCoord coordinate = chunk.coordinate();
    if (floorDivide(worldX, chunkSizeX) != coordinate.x || floorDivide(worldZ, chunkSizeZ) != coordinate.z) {
        return;
    }
    const int localX = positiveModulo(worldX, chunkSizeX);
    const int localZ = positiveModulo(worldZ, chunkSizeZ);
    if (!replaceOnlyAir || chunk.get(localX, y, localZ) == Block::air ||
        chunk.get(localX, y, localZ) == Block::water) {
        chunk.set(localX, y, localZ, block);
    }
}

void TerrainGenerator::populate(Chunk& chunk) const {
    const ChunkCoord coordinate = chunk.coordinate();
    for (int z = 0; z < chunkSizeZ; ++z) {
        const int worldZ = coordinate.z * chunkSizeZ + z;
        for (int x = 0; x < chunkSizeX; ++x) {
            const int worldX = coordinate.x * chunkSizeX + x;
            const int height = surfaceHeight(worldX, worldZ);
            const Block top = surfaceMaterial(biomeAt(worldX, worldZ), height);
            for (int y = 0; y <= height; ++y) {
                Block block = Block::stone;
                if (y == height) {
                    block = top;
                } else if (y >= height - 3) {
                    block = top == Block::sand ? Block::sand : Block::dirt;
                }

                // A broad low-frequency field creates connected chambers; a second field
                // breaks their walls into irregular passages. Keep the floor and soil sealed.
                if (y > 3 && y < height - 4) {
                    const float fx = static_cast<float>(worldX);
                    const float fy = static_cast<float>(y);
                    const float fz = static_cast<float>(worldZ);
                    const float broad = noise_.fbm3D(fx * 0.030F, fy * 0.038F, fz * 0.030F, 3);
                    const float detail = noise_.sample3D(fx * 0.075F, fy * 0.065F, fz * 0.075F);
                    const float caveField = broad * 0.78F + detail * 0.22F;
                    const float depthBias = y < 12 ? 0.08F : 0.0F;
                    if (caveField > 0.46F + depthBias) {
                        block = Block::air;
                    }
                }
                chunk.set(x, y, z, block);
            }
            for (int y = height + 1; y <= seaLevel; ++y) {
                chunk.set(x, y, z, Block::water);
            }
        }
    }
    placeVegetation(chunk);
    placeStructures(chunk);
    chunk.meshDirty = true;
}

void TerrainGenerator::placeVegetation(Chunk& chunk) const {
    const ChunkCoord coordinate = chunk.coordinate();
    const int minimumX = coordinate.x * chunkSizeX;
    const int minimumZ = coordinate.z * chunkSizeZ;
    for (int anchorZ = minimumZ - 2; anchorZ < minimumZ + chunkSizeZ + 2; ++anchorZ) {
        for (int anchorX = minimumX - 2; anchorX < minimumX + chunkSizeX + 2; ++anchorX) {
            const Biome biome = biomeAt(anchorX, anchorZ);
            const int ground = surfaceHeight(anchorX, anchorZ);
            if (ground <= seaLevel + 1) {
                continue;
            }
            const std::uint32_t placement = hash2D(anchorX, anchorZ, 0xA11CEU) % 1000U;
            if (biome == Biome::desert) {
                if (placement < 13U) {
                    const int height = 2 + static_cast<int>(hash2D(anchorX, anchorZ, 0xCA7U) % 3U);
                    for (int y = 1; y <= height; ++y) {
                        setWorldBlock(chunk, anchorX, ground + y, anchorZ, Block::cactus, true);
                    }
                }
                continue;
            }

            const std::uint32_t density = biome == Biome::forest ? 42U : (biome == Biome::tundra ? 10U : 7U);
            if (placement >= density) {
                continue;
            }
            const int trunkHeight = 4 + static_cast<int>(hash2D(anchorX, anchorZ, 0x7EEU) % 3U);
            for (int y = 1; y <= trunkHeight; ++y) {
                setWorldBlock(chunk, anchorX, ground + y, anchorZ, Block::wood, true);
            }
            const int canopyY = ground + trunkHeight;
            for (int dy = -2; dy <= 1; ++dy) {
                const int radius = dy == 1 ? 1 : 2;
                for (int dz = -radius; dz <= radius; ++dz) {
                    for (int dx = -radius; dx <= radius; ++dx) {
                        if (std::abs(dx) + std::abs(dz) > radius + 1 ||
                            (dy == 1 && std::abs(dx) + std::abs(dz) > 1)) {
                            continue;
                        }
                        setWorldBlock(chunk, anchorX + dx, canopyY + dy, anchorZ + dz, Block::leaves, true);
                    }
                }
            }
            setWorldBlock(chunk, anchorX, canopyY, anchorZ, Block::wood);
        }
    }
}

void TerrainGenerator::placeStructures(Chunk& chunk) const {
    constexpr int cellSize = 48;
    constexpr int radius = 4;
    const ChunkCoord coordinate = chunk.coordinate();
    const int minimumX = coordinate.x * chunkSizeX;
    const int minimumZ = coordinate.z * chunkSizeZ;
    const int firstCellX = floorDivide(minimumX - radius, cellSize);
    const int lastCellX = floorDivide(minimumX + chunkSizeX - 1 + radius, cellSize);
    const int firstCellZ = floorDivide(minimumZ - radius, cellSize);
    const int lastCellZ = floorDivide(minimumZ + chunkSizeZ - 1 + radius, cellSize);

    for (int cellZ = firstCellZ; cellZ <= lastCellZ; ++cellZ) {
        for (int cellX = firstCellX; cellX <= lastCellX; ++cellX) {
            if (hash2D(cellX, cellZ, 0xB017DU) % 100U >= 58U) {
                continue;
            }
            const int anchorX = cellX * cellSize + 8 + static_cast<int>(hash2D(cellX, cellZ, 0x51A0U) % 32U);
            const int anchorZ = cellZ * cellSize + 8 + static_cast<int>(hash2D(cellX, cellZ, 0x51A1U) % 32U);
            std::array<int, 5> heights{
                surfaceHeight(anchorX, anchorZ), surfaceHeight(anchorX - radius, anchorZ - radius),
                surfaceHeight(anchorX + radius, anchorZ - radius),
                surfaceHeight(anchorX - radius, anchorZ + radius),
                surfaceHeight(anchorX + radius, anchorZ + radius),
            };
            const auto [lowest, highest] = std::minmax_element(heights.begin(), heights.end());
            if (*lowest <= seaLevel + 1 || *highest - *lowest > 7) {
                continue;
            }
            const int floorY = *highest + 1;
            for (int dz = -radius; dz <= radius; ++dz) {
                for (int dx = -radius; dx <= radius; ++dx) {
                    const int x = anchorX + dx;
                    const int z = anchorZ + dz;
                    for (int y = surfaceHeight(x, z) + 1; y <= floorY; ++y) {
                        setWorldBlock(chunk, x, y, z, Block::brick);
                    }
                    const bool corner = std::abs(dx) == radius && std::abs(dz) == radius;
                    const bool brokenWall = (std::abs(dx) == radius || std::abs(dz) == radius) &&
                                            ((dx + dz + cellX - cellZ) & 3) != 0;
                    const int wallHeight = corner ? 4 + static_cast<int>(hash2D(x, z, 0xF11AU) % 3U)
                                                  : (brokenWall ? 2 : 0);
                    for (int y = 1; y <= wallHeight; ++y) {
                        setWorldBlock(chunk, x, floorY + y, z, Block::brick);
                    }
                }
            }
        }
    }
}

} // namespace eager
