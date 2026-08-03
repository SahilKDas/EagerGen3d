#pragma once

#include "math.hpp"
#include "terrain_generator.hpp"
#include "voxel.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace eager {

class World {
public:
    using ChunkMap = std::unordered_map<ChunkCoord, std::unique_ptr<Chunk>, ChunkCoordHash>;

    explicit World(std::uint32_t seed = 0xE43A9B17U, int loadRadius = 20);

    // Generates at most generationBudget chunks, bounding main-loop latency.
    void update(const Vec3& cameraPosition, int generationBudget = 1);

    [[nodiscard]] Block blockAt(int worldX, int worldY, int worldZ) const;
    [[nodiscard]] int surfaceHeightAt(int worldX, int worldZ) const {
        return generator_.surfaceHeight(worldX, worldZ);
    }
    [[nodiscard]] float surfaceHeightValueAt(int worldX, int worldZ) const {
        return generator_.surfaceHeightValue(worldX, worldZ);
    }
    [[nodiscard]] Biome biomeAt(int worldX, int worldZ) const { return generator_.biomeAt(worldX, worldZ); }
    [[nodiscard]] CaveBiome caveBiomeAt(int worldX, int worldY, int worldZ) const {
        return generator_.caveBiomeAt(worldX, worldY, worldZ);
    }
    [[nodiscard]] Chunk* findChunk(ChunkCoord coordinate);
    [[nodiscard]] const Chunk* findChunk(ChunkCoord coordinate) const;
    [[nodiscard]] const ChunkMap& chunks() const { return chunks_; }
    [[nodiscard]] ChunkMap& chunks() { return chunks_; }
    [[nodiscard]] int loadRadius() const { return loadRadius_; }
    [[nodiscard]] std::size_t maximumChunkCount() const;
    [[nodiscard]] std::size_t voxelMemoryBytes() const { return chunks_.size() * voxelsPerChunk; }
    [[nodiscard]] ChunkCoord center() const { return center_; }

private:
    void rebuildLoadQueue(ChunkCoord center);
    void unloadDistantChunks(ChunkCoord center);
    void markHorizontalNeighborsDirty(ChunkCoord coordinate);
    [[nodiscard]] bool insideLoadRadius(ChunkCoord coordinate, ChunkCoord center) const;

    TerrainGenerator generator_;
    ChunkMap chunks_;
    std::vector<ChunkCoord> loadQueue_;
    std::size_t loadCursor_{};
    ChunkCoord center_{};
    int loadRadius_{};
    bool initialized_{};
};

} // namespace eager
