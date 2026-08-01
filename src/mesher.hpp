#pragma once

#include "voxel.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace eager {

class World;

#pragma pack(push, 1)
struct Vertex {
    std::uint8_t x{};
    std::uint8_t y{};
    std::uint8_t z{};
    std::uint8_t material{};
    std::int8_t normalX{};
    std::int8_t normalY{};
    std::int8_t normalZ{};
    std::uint8_t ambient{255};
};
#pragma pack(pop)

static_assert(sizeof(Vertex) == 8, "compact voxel vertices must remain 8 bytes");

struct ChunkMesh {
    std::vector<Vertex> vertices;
    bool capacityExceeded{};

    [[nodiscard]] std::size_t bytes() const { return vertices.size() * sizeof(Vertex); }
    [[nodiscard]] std::size_t quadCount() const { return vertices.size() / 6; }
};

class Mesher {
public:
    // 300k compact vertices cap transient CPU memory at ~2.29 MiB per build.
    static constexpr std::size_t maximumVerticesPerChunk = 300'000;

    [[nodiscard]] ChunkMesh build(const Chunk& chunk, const World& world) const;
    void buildInto(const Chunk& chunk, const World& world, ChunkMesh& output) const;
};

} // namespace eager
