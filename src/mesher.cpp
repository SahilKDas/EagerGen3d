#include "mesher.hpp"

#include "world.hpp"

#include <array>
#include <cstdint>

namespace eager {
namespace {

struct MaskCell {
    Block block{Block::air};
    std::int8_t direction{};

    constexpr bool operator==(const MaskCell&) const = default;
};

constexpr bool opaque(Block block) { return block != Block::air && block != Block::water; }

Vertex makeVertex(const std::array<int, 3>& position, Block block, int axis, int direction) {
    Vertex vertex{};
    vertex.x = static_cast<std::uint8_t>(position[0]);
    vertex.y = static_cast<std::uint8_t>(position[1]);
    vertex.z = static_cast<std::uint8_t>(position[2]);
    vertex.material = static_cast<std::uint8_t>(block);
    auto* normal = &vertex.normalX;
    normal[axis] = static_cast<std::int8_t>(direction);
    // Mild directional ambient term without a texture or extra float attributes.
    vertex.ambient = static_cast<std::uint8_t>(axis == 1 ? (direction > 0 ? 127 : 75) : 102);
    return vertex;
}

} // namespace

ChunkMesh Mesher::build(const Chunk& chunk, const World& world) const {
    ChunkMesh mesh;
    buildInto(chunk, world, mesh);
    return mesh;
}

void Mesher::buildInto(const Chunk& chunk, const World& world, ChunkMesh& mesh) const {
    constexpr std::array<int, 3> dimensions{chunkSizeX, chunkSizeY, chunkSizeZ};
    constexpr std::size_t maximumMaskSize = static_cast<std::size_t>(chunkSizeY * chunkSizeZ);
    std::array<MaskCell, maximumMaskSize> mask{};
    mesh.opaqueVertices.clear();
    mesh.waterVertices.clear();
    mesh.capacityExceeded = false;
    if (mesh.opaqueVertices.capacity() < 24'576) {
        mesh.opaqueVertices.reserve(24'576);
    }
    if (mesh.waterVertices.capacity() < 3'072) {
        mesh.waterVertices.reserve(3'072);
    }

    const ChunkCoord coordinate = chunk.coordinate();
    const std::array<int, 3> origin{coordinate.x * chunkSizeX, 0, coordinate.z * chunkSizeZ};
    auto sample = [&](const std::array<int, 3>& local) {
        return world.blockAt(origin[0] + local[0], local[1], origin[2] + local[2]);
    };

    for (int axis = 0; axis < 3; ++axis) {
        const int u = (axis + 1) % 3;
        const int v = (axis + 2) % 3;
        std::array<int, 3> position{};
        std::array<int, 3> step{};
        step[axis] = 1;

        for (position[axis] = -1; position[axis] < dimensions[axis];) {
            std::size_t maskIndex = 0;
            for (position[v] = 0; position[v] < dimensions[v]; ++position[v]) {
                for (position[u] = 0; position[u] < dimensions[u]; ++position[u]) {
                    const std::array<int, 3> next{position[0] + step[0], position[1] + step[1],
                                                  position[2] + step[2]};
                    const Block before = sample(position);
                    const Block after = sample(next);
                    MaskCell cell{};
                    if (opaque(before) && !opaque(after) && position[axis] >= 0) {
                        cell = {before, 1};
                    } else if (!opaque(before) && opaque(after) && position[axis] < dimensions[axis] - 1) {
                        cell = {after, -1};
                    } else if (before == Block::water && after == Block::air && position[axis] >= 0) {
                        cell = {before, 1};
                    } else if (before == Block::air && after == Block::water &&
                               position[axis] < dimensions[axis] - 1) {
                        cell = {after, -1};
                    }
                    mask[maskIndex++] = cell;
                }
            }

            ++position[axis];
            maskIndex = 0;
            for (int j = 0; j < dimensions[v]; ++j) {
                for (int i = 0; i < dimensions[u];) {
                    const MaskCell cell = mask[maskIndex];
                    if (cell.direction == 0) {
                        ++i;
                        ++maskIndex;
                        continue;
                    }

                    int width = 1;
                    while (i + width < dimensions[u] && mask[maskIndex + width] == cell) {
                        ++width;
                    }
                    int height = 1;
                    bool canGrow = true;
                    while (j + height < dimensions[v] && canGrow) {
                        for (int k = 0; k < width; ++k) {
                            if (!(mask[maskIndex + static_cast<std::size_t>(k + height * dimensions[u])] == cell)) {
                                canGrow = false;
                                break;
                            }
                        }
                        if (canGrow) {
                            ++height;
                        }
                    }

                    if (mesh.vertexCount() + 6 > maximumVerticesPerChunk) {
                        mesh.capacityExceeded = true;
                        return;
                    }

                    position[u] = i;
                    position[v] = j;
                    std::array<int, 3> du{};
                    std::array<int, 3> dv{};
                    du[u] = width;
                    dv[v] = height;
                    const std::array<int, 3> p = position;
                    const std::array<int, 3> pu{p[0] + du[0], p[1] + du[1], p[2] + du[2]};
                    const std::array<int, 3> pv{p[0] + dv[0], p[1] + dv[1], p[2] + dv[2]};
                    const std::array<int, 3> puv{pu[0] + dv[0], pu[1] + dv[1], pu[2] + dv[2]};

                    auto emit = [&](const std::array<int, 3>& vertexPosition) {
                        auto& vertices = cell.block == Block::water ? mesh.waterVertices : mesh.opaqueVertices;
                        vertices.push_back(makeVertex(vertexPosition, cell.block, axis, cell.direction));
                    };
                    if (cell.direction > 0) {
                        emit(p); emit(pu); emit(puv);
                        emit(p); emit(puv); emit(pv);
                    } else {
                        emit(p); emit(pv); emit(puv);
                        emit(p); emit(puv); emit(pu);
                    }

                    for (int dy = 0; dy < height; ++dy) {
                        for (int dx = 0; dx < width; ++dx) {
                            mask[maskIndex + static_cast<std::size_t>(dx + dy * dimensions[u])] = {};
                        }
                    }
                    i += width;
                    maskIndex += static_cast<std::size_t>(width);
                }
            }
        }
    }
}

} // namespace eager
