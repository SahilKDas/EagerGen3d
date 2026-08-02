#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace eager {

inline constexpr int chunkSizeX = 16;
inline constexpr int chunkSizeY = 256;
inline constexpr int chunkSizeZ = 16;
inline constexpr std::size_t voxelsPerChunk = chunkSizeX * chunkSizeY * chunkSizeZ;

enum class Block : std::uint8_t {
    air = 0,
    grass = 1,
    dirt = 2,
    stone = 3,
    water = 4,
    sand = 5,
    snow = 6,
    wood = 7,
    leaves = 8,
    brick = 9,
    cactus = 10,
    limestone = 11,
    caveMoss = 12,
    crystal = 13,
    basalt = 14,
    terrainBlend = 15,
};

struct ChunkCoord {
    int x{};
    int z{};

    constexpr bool operator==(const ChunkCoord&) const = default;
};

struct ChunkCoordHash {
    std::size_t operator()(const ChunkCoord& coord) const noexcept {
        const auto x = static_cast<std::uint32_t>(coord.x);
        const auto z = static_cast<std::uint32_t>(coord.z);
        std::uint64_t bits = (static_cast<std::uint64_t>(x) << 32U) | z;
        bits ^= bits >> 30U;
        bits *= 0xbf58476d1ce4e5b9ULL;
        bits ^= bits >> 27U;
        bits *= 0x94d049bb133111ebULL;
        return static_cast<std::size_t>(bits ^ (bits >> 31U));
    }
};

class Chunk {
public:
    explicit Chunk(ChunkCoord coordinate = {}) : coordinate_(coordinate) { voxels_.fill(Block::air); }

    [[nodiscard]] static constexpr std::size_t index(int x, int y, int z) {
        return static_cast<std::size_t>(x + chunkSizeX * (z + chunkSizeZ * y));
    }

    [[nodiscard]] Block get(int x, int y, int z) const { return voxels_[index(x, y, z)]; }
    void set(int x, int y, int z, Block block) { voxels_[index(x, y, z)] = block; }

    [[nodiscard]] ChunkCoord coordinate() const { return coordinate_; }
    [[nodiscard]] const std::array<Block, voxelsPerChunk>& voxels() const { return voxels_; }

    bool meshDirty{true};

private:
    ChunkCoord coordinate_;
    std::array<Block, voxelsPerChunk> voxels_;
};

static_assert(sizeof(Block) == 1);
static_assert(voxelsPerChunk == 65536);

inline constexpr int floorDivide(int value, int divisor) {
    const int quotient = value / divisor;
    const int remainder = value % divisor;
    return quotient - (remainder < 0 ? 1 : 0);
}

inline constexpr int positiveModulo(int value, int divisor) {
    const int remainder = value % divisor;
    return remainder < 0 ? remainder + divisor : remainder;
}

} // namespace eager
