#include "world.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace eager {

World::World(std::uint32_t seed, int loadRadius) : generator_(seed), loadRadius_(loadRadius) {
    if (loadRadius < 1 || loadRadius > 12) {
        throw std::invalid_argument("chunk load radius must be between 1 and 12");
    }
    chunks_.reserve(maximumChunkCount());
    loadQueue_.reserve(maximumChunkCount());
}

std::size_t World::maximumChunkCount() const {
    const std::size_t diameter = static_cast<std::size_t>(loadRadius_ * 2 + 1);
    return diameter * diameter;
}

bool World::insideLoadRadius(ChunkCoord coordinate, ChunkCoord center) const {
    return std::abs(coordinate.x - center.x) <= loadRadius_ &&
           std::abs(coordinate.z - center.z) <= loadRadius_;
}

void World::rebuildLoadQueue(ChunkCoord center) {
    loadQueue_.clear();
    loadCursor_ = 0;
    for (int dz = -loadRadius_; dz <= loadRadius_; ++dz) {
        for (int dx = -loadRadius_; dx <= loadRadius_; ++dx) {
            loadQueue_.push_back({center.x + dx, center.z + dz});
        }
    }
    std::sort(loadQueue_.begin(), loadQueue_.end(), [center](ChunkCoord a, ChunkCoord b) {
        const int distanceA = (a.x - center.x) * (a.x - center.x) + (a.z - center.z) * (a.z - center.z);
        const int distanceB = (b.x - center.x) * (b.x - center.x) + (b.z - center.z) * (b.z - center.z);
        return distanceA == distanceB ? (a.x == b.x ? a.z < b.z : a.x < b.x) : distanceA < distanceB;
    });
}

void World::markHorizontalNeighborsDirty(ChunkCoord coordinate) {
    constexpr ChunkCoord offsets[]{{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    for (const ChunkCoord offset : offsets) {
        if (Chunk* neighbor = findChunk({coordinate.x + offset.x, coordinate.z + offset.z})) {
            neighbor->meshDirty = true;
        }
    }
}

void World::unloadDistantChunks(ChunkCoord center) {
    for (auto iterator = chunks_.begin(); iterator != chunks_.end();) {
        if (!insideLoadRadius(iterator->first, center)) {
            const ChunkCoord removed = iterator->first;
            iterator = chunks_.erase(iterator);
            markHorizontalNeighborsDirty(removed);
        } else {
            ++iterator;
        }
    }
}

void World::update(const Vec3& cameraPosition, int generationBudget) {
    const int worldX = static_cast<int>(std::floor(cameraPosition.x));
    const int worldZ = static_cast<int>(std::floor(cameraPosition.z));
    const ChunkCoord newCenter{floorDivide(worldX, chunkSizeX), floorDivide(worldZ, chunkSizeZ)};
    if (!initialized_ || newCenter != center_) {
        center_ = newCenter;
        initialized_ = true;
        unloadDistantChunks(center_);
        rebuildLoadQueue(center_);
    }

    int generated = 0;
    while (generated < std::max(generationBudget, 0) && loadCursor_ < loadQueue_.size()) {
        const ChunkCoord coordinate = loadQueue_[loadCursor_++];
        if (!insideLoadRadius(coordinate, center_) || chunks_.contains(coordinate)) {
            continue;
        }
        auto chunk = std::make_unique<Chunk>(coordinate);
        generator_.populate(*chunk);
        chunks_.emplace(coordinate, std::move(chunk));
        markHorizontalNeighborsDirty(coordinate);
        ++generated;
    }
}

Chunk* World::findChunk(ChunkCoord coordinate) {
    const auto iterator = chunks_.find(coordinate);
    return iterator == chunks_.end() ? nullptr : iterator->second.get();
}

const Chunk* World::findChunk(ChunkCoord coordinate) const {
    const auto iterator = chunks_.find(coordinate);
    return iterator == chunks_.end() ? nullptr : iterator->second.get();
}

Block World::blockAt(int worldX, int worldY, int worldZ) const {
    if (worldY < 0 || worldY >= chunkSizeY) {
        return Block::air;
    }
    const ChunkCoord coordinate{floorDivide(worldX, chunkSizeX), floorDivide(worldZ, chunkSizeZ)};
    const Chunk* chunk = findChunk(coordinate);
    if (chunk == nullptr) {
        return Block::air;
    }
    return chunk->get(positiveModulo(worldX, chunkSizeX), worldY,
                      positiveModulo(worldZ, chunkSizeZ));
}

} // namespace eager
