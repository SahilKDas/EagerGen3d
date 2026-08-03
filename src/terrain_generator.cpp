#include "terrain_generator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace eager {

namespace {
float smoothstep(float edge0, float edge1, float value) {
    const float t = std::clamp((value - edge0) / (edge1 - edge0), 0.0F, 1.0F);
    return t * t * (3.0F - 2.0F * t);
}
} // namespace

float TerrainGenerator::mountainFactor(int worldX, int worldZ) const {
    const float x = static_cast<float>(worldX);
    const float z = static_cast<float>(worldZ);
    const float rangeField = noise_.fbm2D(x * 0.00125F + 43.7F, z * 0.00125F - 22.4F, 4, 2.0F, 0.52F);
    const float breakup = noise_.sample2D(x * 0.0032F - 8.6F, z * 0.0032F + 71.2F) * 0.12F;
    return smoothstep(0.10F, 0.40F, rangeField + breakup);
}

float TerrainGenerator::erosionAmount(int worldX, int worldZ, float mountain) const {
    const float x = static_cast<float>(worldX);
    const float z = static_cast<float>(worldZ);
    // Near-zero contours form continuous drainage lines. The second, finer field only
    // contributes where rainfall is present, producing branching tributaries instead of
    // uniformly roughening the landscape.
    const float drainage = std::abs(noise_.fbm2D(x * 0.0064F + 208.0F,
                                                  z * 0.0064F - 137.0F, 3, 2.05F, 0.51F));
    const float tributary = std::abs(noise_.sample2D(x * 0.016F - 73.0F, z * 0.016F + 41.0F));
    const float mainChannel = 1.0F - smoothstep(0.018F, 0.105F, drainage);
    const float branchChannel = (1.0F - smoothstep(0.020F, 0.095F, tributary)) * mainChannel;
    const float rainfall = smoothstep(-0.32F, 0.38F,
        noise_.fbm2D(x * 0.0028F - 19.0F, z * 0.0028F + 87.0F, 2));
    const float mainCut = mainChannel * (2.0F + rainfall * 5.0F + mountain * 9.0F);
    const float branchCut = branchChannel * (1.0F + rainfall * 3.0F + mountain * 2.0F);
    return std::clamp(mainCut + branchCut, 0.0F, 20.0F);
}

float TerrainGenerator::erosionAt(int worldX, int worldZ) const {
    return erosionAmount(worldX, worldZ, mountainFactor(worldX, worldZ));
}

Biome TerrainGenerator::biomeAt(int worldX, int worldZ) const {
    const float x = static_cast<float>(worldX);
    const float z = static_cast<float>(worldZ);
    const float temperature = noise_.fbm2D(x * 0.0024F + 17.3F, z * 0.0024F - 9.1F, 3);
    const float moisture = noise_.fbm2D(x * 0.0031F - 31.7F, z * 0.0031F + 12.8F, 3);
    if (mountainFactor(worldX, worldZ) > 0.12F) {
        return Biome::alpine;
    }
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

CaveBiome TerrainGenerator::caveBiomeAt(int worldX, int y, int worldZ) const {
    const float x = static_cast<float>(worldX);
    const float vertical = static_cast<float>(y);
    const float z = static_cast<float>(worldZ);
    const float region = noise_.fbm3D(x * 0.0042F + 113.0F, vertical * 0.0060F,
                                      z * 0.0042F - 47.0F, 2, 2.0F, 0.53F);
    const float moisture = noise_.sample3D(x * 0.0065F - 29.0F, vertical * 0.0045F + 61.0F,
                                           z * 0.0065F + 19.0F);
    if (y < 38 && region > -0.04F) return CaveBiome::volcanic;
    if (moisture > 0.24F) return CaveBiome::lush;
    if (y < 118 && region < -0.18F) return CaveBiome::crystal;
    return CaveBiome::limestone;
}

float TerrainGenerator::surfaceHeightValue(int worldX, int worldZ) const {
    const float x = static_cast<float>(worldX);
    const float z = static_cast<float>(worldZ);
    const float continental = noise_.fbm2D(x * 0.0045F, z * 0.0045F, 4, 2.0F, 0.52F);
    const float hills = noise_.fbm2D(x * 0.015F, z * 0.015F, 4, 2.05F, 0.48F);
    const float detail = noise_.sample2D(x * 0.055F, z * 0.055F);
    const float mountain = mountainFactor(worldX, worldZ);
    const float ridgeA = 1.0F - std::abs(noise_.sample2D(x * 0.0052F + 91.0F, z * 0.0052F - 34.0F));
    const float ridgeB = 1.0F - std::abs(noise_.sample2D(x * 0.0107F - 15.0F, z * 0.0107F + 58.0F));
    const float ridge = std::pow(std::clamp(ridgeA * 0.72F + ridgeB * 0.28F, 0.0F, 1.0F), 2.6F);
    float biomeOffset = 0.0F;
    const Biome biome = biomeAt(worldX, worldZ);
    if (biome == Biome::desert) {
        biomeOffset = -2.0F;
    } else if (biome == Biome::tundra) {
        biomeOffset = 3.0F;
    }
    const float erosion = erosionAmount(worldX, worldZ, mountain);
    const float height = 55.0F + continental * 22.0F + hills * 11.0F + detail * 2.0F +
                         biomeOffset + mountain * (58.0F + ridge * 132.0F) - erosion;
    return std::clamp(height, 12.0F, static_cast<float>(chunkSizeY - 11));
}

int TerrainGenerator::surfaceHeight(int worldX, int worldZ) const {
    return static_cast<int>(std::round(surfaceHeightValue(worldX, worldZ)));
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

int TerrainGenerator::caveOpeningDepthAt(int worldX, int worldZ) const {
    constexpr int cellSize = 80;
    int deepest{};
    const int centerCellX = floorDivide(worldX, cellSize);
    const int centerCellZ = floorDivide(worldZ, cellSize);
    for (int cellZ = centerCellZ - 1; cellZ <= centerCellZ + 1; ++cellZ) {
        for (int cellX = centerCellX - 1; cellX <= centerCellX + 1; ++cellX) {
            if (hash2D(cellX, cellZ, 0xC4A7EU) % 100U >= 58U) continue;
            const int anchorX = cellX * cellSize + 10 +
                                static_cast<int>(hash2D(cellX, cellZ, 0xE171U) % 60U);
            const int anchorZ = cellZ * cellSize + 10 +
                                static_cast<int>(hash2D(cellX, cellZ, 0xE172U) % 60U);
            const int radius = 3 + static_cast<int>(hash2D(cellX, cellZ, 0xE173U) % 4U);
            const int dx = worldX - anchorX;
            const int dz = worldZ - anchorZ;
            const int distanceSquared = dx * dx + dz * dz;
            if (distanceSquared > radius * radius) continue;
            const int radialDistance = static_cast<int>(std::sqrt(static_cast<float>(distanceSquared)));
            const int centerDepth = 30 + static_cast<int>(hash2D(cellX, cellZ, 0xE174U) % 19U);
            deepest = std::max(deepest, centerDepth - radialDistance * 3);
        }
    }
    return deepest;
}

bool TerrainGenerator::shouldCarveCave(int worldX, int y, int worldZ, int height,
                                       int openingDepth) const {
    if (y <= 3 || y > height) return false;
    if (openingDepth > 0 && height > seaLevel + 4 && y >= height - openingDepth) return true;
    if (y >= std::min(height - 3, 190)) return false;

    const float fx = static_cast<float>(worldX);
    const float fy = static_cast<float>(y);
    const float fz = static_cast<float>(worldZ);
    const float broad = noise_.fbm3D(fx * 0.030F, fy * 0.038F, fz * 0.030F, 3);
    const float detail = noise_.sample3D(fx * 0.075F, fy * 0.065F, fz * 0.075F);
    const float caveField = broad * 0.78F + detail * 0.22F;
    const float depthBias = y < 12 ? 0.08F : 0.0F;
    const bool chamber = caveField > 0.46F + depthBias;

    // A much lower-frequency field produces large chambers near the bottom of the world.
    // A vertical bias keeps them away from bedrock while retaining tall silhouettes.
    const float deep = noise_.fbm3D(fx * 0.011F + 37.0F, fy * 0.016F - 11.0F,
                                    fz * 0.011F + 73.0F, 2, 2.1F, 0.54F);
    const float depthBand = std::clamp(1.0F - std::abs(fy - 42.0F) / 48.0F, 0.0F, 1.0F);
    const bool deepChamber = y < 94 && deep > 0.48F - depthBand * 0.10F;

    // Intersections of two nearly-zero fields behave like long worm tunnels and link the
    // chamber systems without allocating or tracing explicit splines.
    const bool deepTunnel = y < 132 && std::abs(broad + deep * 0.24F) < 0.050F &&
                            std::abs(detail - deep * 0.31F) < 0.12F;
    return chamber || deepChamber || deepTunnel;
}

Block TerrainGenerator::surfaceMaterial(Biome biome, int height, int slope) const {
    if (height >= 145) {
        return slope >= 7 ? Block::stone : Block::snow;
    }
    if (biome == Biome::alpine && slope >= 4) {
        return Block::stone;
    }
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
    constexpr int heightGridWidth = chunkSizeX + 2;
    constexpr int heightGridDepth = chunkSizeZ + 2;
    std::array<int, heightGridWidth * heightGridDepth> heightGrid{};
    auto heightIndex = [](int x, int z) {
        return static_cast<std::size_t>((x + 1) + heightGridWidth * (z + 1));
    };
    for (int z = -1; z <= chunkSizeZ; ++z) {
        for (int x = -1; x <= chunkSizeX; ++x) {
            heightGrid[heightIndex(x, z)] = surfaceHeight(coordinate.x * chunkSizeX + x,
                                                         coordinate.z * chunkSizeZ + z);
        }
    }
    for (int z = 0; z < chunkSizeZ; ++z) {
        const int worldZ = coordinate.z * chunkSizeZ + z;
        for (int x = 0; x < chunkSizeX; ++x) {
            const int worldX = coordinate.x * chunkSizeX + x;
            const int height = heightGrid[heightIndex(x, z)];
            const int openingDepth = caveOpeningDepthAt(worldX, worldZ);
            constexpr int caveStratumHeight = 16;
            constexpr int caveStratumCount = chunkSizeY / caveStratumHeight;
            std::array<CaveBiome, caveStratumCount> caveStrata{};
            for (int stratum = 0; stratum < caveStratumCount; ++stratum) {
                caveStrata[static_cast<std::size_t>(stratum)] =
                    caveBiomeAt(worldX, stratum * caveStratumHeight + caveStratumHeight / 2, worldZ);
            }
            const int slope = std::max({std::abs(height - heightGrid[heightIndex(x - 1, z)]),
                                        std::abs(height - heightGrid[heightIndex(x + 1, z)]),
                                        std::abs(height - heightGrid[heightIndex(x, z - 1)]),
                                        std::abs(height - heightGrid[heightIndex(x, z + 1)])});
            const Biome biome = biomeAt(worldX, worldZ);
            const Block top = surfaceMaterial(biome, height, slope);
            for (int y = 0; y <= height; ++y) {
                Block block = Block::stone;
                if (y == height) {
                    block = top;
                } else if (y >= height - 3) {
                    block = top == Block::sand ? Block::sand
                          : biome == Biome::alpine ? Block::stone
                                                  : Block::dirt;
                }

                if (block == Block::stone && y > 3 && y < height - 3) {
                    const CaveBiome caveBiome = caveStrata[static_cast<std::size_t>(y / caveStratumHeight)];
                    switch (caveBiome) {
                    case CaveBiome::lush:
                        block = Block::caveMoss;
                        break;
                    case CaveBiome::crystal:
                        block = hash2D(worldX + y * 17, worldZ - y * 31, 0xC2757A1U) % 23U == 0U
                                    ? Block::crystal : Block::limestone;
                        break;
                    case CaveBiome::volcanic:
                        block = Block::basalt;
                        break;
                    default:
                        block = Block::limestone;
                        break;
                    }
                }

                if (shouldCarveCave(worldX, y, worldZ, height, openingDepth)) block = Block::air;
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
            if (ground <= seaLevel + 1 || caveOpeningDepthAt(anchorX, anchorZ) > 0) {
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

            if (biome == Biome::alpine && ground > 178) {
                continue;
            }
            const std::uint32_t density = biome == Biome::forest ? 42U
                                          : biome == Biome::tundra ? 10U
                                          : biome == Biome::alpine ? (ground > 145 ? 4U : 11U)
                                                                  : 7U;
            if (placement >= density) {
                continue;
            }
            const int trunkHeight = 4 + static_cast<int>(hash2D(anchorX, anchorZ, 0x7EEU) % 3U);
            for (int y = 1; y <= trunkHeight; ++y) {
                setWorldBlock(chunk, anchorX, ground + y, anchorZ, Block::wood, true);
            }
            const int canopyY = ground + trunkHeight;
            const bool conifer = biome == Biome::tundra || biome == Biome::alpine;
            const int canopyBottom = conifer ? -3 : -2;
            for (int dy = canopyBottom; dy <= 1; ++dy) {
                const int radius = conifer ? (dy == 1 ? 0 : (dy % 2 == 0 ? 2 : 1)) : (dy == 1 ? 1 : 2);
                for (int dz = -radius; dz <= radius; ++dz) {
                    for (int dx = -radius; dx <= radius; ++dx) {
                        if (std::abs(dx) + std::abs(dz) > radius + 1 ||
                            (dy == 1 && std::abs(dx) + std::abs(dz) > (conifer ? 0 : 1))) {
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
            if (biomeAt(anchorX, anchorZ) == Biome::alpine) {
                continue;
            }
            if (caveOpeningDepthAt(anchorX, anchorZ) > 0) continue;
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
