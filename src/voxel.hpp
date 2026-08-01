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
inline constexpr std::size_t packedVoxelBytes = (voxelsPerChunk + 1U) / 2U;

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
    explicit Chunk(ChunkCoord coordinate = {}) : coordinate_(coordinate) { voxels_.fill(0U); }

    [[nodiscard]] static constexpr std::size_t index(int x, int y, int z) {
        return static_cast<std::size_t>(x + chunkSizeX * (z + chunkSizeZ * y));
    }

    [[nodiscard]] Block get(int x, int y, int z) const {
        const std::size_t voxel = index(x, y, z);
        const std::uint8_t packed = voxels_[voxel >> 1U];
        const std::uint8_t shift = static_cast<std::uint8_t>((voxel & 1U) * 4U);
        return static_cast<Block>((packed >> shift) & 0x0FU);
    }

    void set(int x, int y, int z, Block block) {
        const std::size_t voxel = index(x, y, z);
        const std::size_t byte = voxel >> 1U;
        const std::uint8_t shift = static_cast<std::uint8_t>((voxel & 1U) * 4U);
        const std::uint8_t mask = static_cast<std::uint8_t>(0x0FU << shift);
        const std::uint8_t value = static_cast<std::uint8_t>(block);
        voxels_[byte] = static_cast<std::uint8_t>((voxels_[byte] & ~mask) | ((value & 0x0FU) << shift));
    }

    [[nodiscard]] ChunkCoord coordinate() const { return coordinate_; }
    bool meshDirty{true};

private:
    ChunkCoord coordinate_;
    std::array<std::uint8_t, packedVoxelBytes> voxels_;
};

static_assert(sizeof(Block) == 1);
static_assert(voxelsPerChunk == 65536);
static_assert(static_cast<std::uint8_t>(Block::cactus) <= 0x0F);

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
