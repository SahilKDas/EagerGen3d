#pragma once

#include "voxel.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace eager {

class World;

#pragma pack(push, 1)
struct Vertex {
    std::uint16_t x{};
    std::uint16_t y{};
    std::uint16_t z{};
    std::uint8_t material{};
    std::int8_t normalX{};
    std::int8_t normalY{};
    std::int8_t normalZ{};

    constexpr bool operator==(const Vertex&) const = default;
};
#pragma pack(pop)

static_assert(sizeof(Vertex) == 10, "fixed-point surface vertices must remain 10 bytes");

struct ChunkMesh {
    std::vector<Vertex> opaqueVertices;
    std::vector<Vertex> caveVertices;
    std::vector<Vertex> waterVertices;
    bool capacityExceeded{};

    [[nodiscard]] std::size_t vertexCount() const {
        return opaqueVertices.size() + caveVertices.size() + waterVertices.size();
    }
    [[nodiscard]] std::size_t bytes() const { return vertexCount() * sizeof(Vertex); }
    [[nodiscard]] std::size_t triangleCount() const { return vertexCount() / 3; }
};

enum class MeshDetail : std::uint8_t {
    fullSurface,
    distantHeightfield,
};

class Mesher {
public:
    // 300k fixed-point vertices cap transient CPU memory at ~2.86 MiB per build.
    static constexpr std::size_t maximumVerticesPerChunk = 300'000;
    // One-block edge sampling keeps the heightfield boundary vertex-for-vertex compatible
    // with the full marching-tetrahedra mesh and prevents LOD T-junction cracks.
    static constexpr int distantCellSize = 1;

    [[nodiscard]] ChunkMesh build(const Chunk& chunk, const World& world,
                                  MeshDetail detail = MeshDetail::fullSurface) const;
    void buildInto(const Chunk& chunk, const World& world, ChunkMesh& output,
                   MeshDetail detail = MeshDetail::fullSurface) const;
};

} // namespace eager
