#include "terrain_generator.hpp"

#include <algorithm>
#include <cmath>

namespace eager {

int TerrainGenerator::surfaceHeight(int worldX, int worldZ) const {
    const float x = static_cast<float>(worldX);
    const float z = static_cast<float>(worldZ);
    const float continental = noise_.fbm2D(x * 0.0045F, z * 0.0045F, 4, 2.0F, 0.52F);
    const float hills = noise_.fbm2D(x * 0.015F, z * 0.015F, 4, 2.05F, 0.48F);
    const float detail = noise_.sample2D(x * 0.055F, z * 0.055F);
    const int height = static_cast<int>(std::round(55.0F + continental * 22.0F + hills * 11.0F +
                                                   detail * 2.0F));
    return std::clamp(height, 12, chunkSizeY - 2);
}

void TerrainGenerator::populate(Chunk& chunk) const {
    const ChunkCoord coordinate = chunk.coordinate();
    for (int z = 0; z < chunkSizeZ; ++z) {
        const int worldZ = coordinate.z * chunkSizeZ + z;
        for (int x = 0; x < chunkSizeX; ++x) {
            const int worldX = coordinate.x * chunkSizeX + x;
            const int height = surfaceHeight(worldX, worldZ);
            for (int y = 0; y <= height; ++y) {
                Block block = Block::stone;
                if (y == height) {
                    block = Block::grass;
                } else if (y >= height - 3) {
                    block = Block::dirt;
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
        }
    }
    chunk.meshDirty = true;
}

} // namespace eager
