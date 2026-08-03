#include "mesher.hpp"

#include "math.hpp"
#include "world.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

namespace eager {
namespace {

constexpr int fixedPointScale = 16;
constexpr int fieldMinimumX = -2;
constexpr int fieldMaximumX = chunkSizeX + 2;
constexpr int fieldMinimumY = -3;
constexpr int fieldMaximumY = chunkSizeY + 2;
constexpr int fieldMinimumZ = -2;
constexpr int fieldMaximumZ = chunkSizeZ + 2;
constexpr int fieldSizeX = fieldMaximumX - fieldMinimumX + 1;
constexpr int fieldSizeY = fieldMaximumY - fieldMinimumY + 1;
constexpr int fieldSizeZ = fieldMaximumZ - fieldMinimumZ + 1;
constexpr std::size_t fieldSampleCount =
    static_cast<std::size_t>(fieldSizeX * fieldSizeY * fieldSizeZ);

constexpr std::array<std::array<int, 3>, 8> cubeCorners{{
    {{0, 0, 0}}, {{1, 0, 0}}, {{1, 1, 0}}, {{0, 1, 0}},
    {{0, 0, 1}}, {{1, 0, 1}}, {{1, 1, 1}}, {{0, 1, 1}},
}};

// Six tetrahedra around the 0 -> 6 body diagonal. The same split in every cell and chunk
// guarantees that adjacent cells choose identical diagonals on their shared faces.
constexpr std::array<std::array<int, 4>, 6> tetrahedra{{
    {{0, 5, 1, 6}}, {{0, 1, 2, 6}}, {{0, 2, 3, 6}},
    {{0, 3, 7, 6}}, {{0, 7, 4, 6}}, {{0, 4, 5, 6}},
}};

constexpr bool solid(Block block) { return block != Block::air && block != Block::water; }

constexpr bool caveMaterial(Block block) {
    return block == Block::limestone || block == Block::caveMoss ||
           block == Block::crystal || block == Block::basalt;
}

constexpr int materialPriority(Block block) {
    switch (block) {
    case Block::snow: return 10;
    case Block::grass: return 9;
    case Block::sand: return 8;
    case Block::leaves: return 7;
    case Block::cactus: return 6;
    case Block::wood: return 5;
    case Block::brick: return 4;
    case Block::crystal: return 4;
    case Block::caveMoss: return 3;
    case Block::limestone: return 2;
    case Block::basalt: return 2;
    case Block::dirt: return 3;
    case Block::stone: return 2;
    default: return 0;
    }
}

struct SurfaceSample {
    Vec3 position;
    Vec3 outwardNormal;
    float density{};
    Block block{Block::air};
};

struct SurfacePoint {
    Vec3 position;
    Vec3 normal;
};

std::int8_t quantizeNormal(float value) {
    return static_cast<std::int8_t>(std::clamp(std::lround(value * 127.0F), -127L, 127L));
}

std::uint16_t quantizePosition(float value, float maximum) {
    return static_cast<std::uint16_t>(
        std::clamp(std::lround(value * static_cast<float>(fixedPointScale)), 0L,
                   std::lround(maximum * static_cast<float>(fixedPointScale))));
}

Vertex makeVertex(const SurfacePoint& point, Block material) {
    const Vec3 normal = normalize(point.normal);
    return {
        .x = quantizePosition(point.position.x, static_cast<float>(chunkSizeX + 1)),
        .y = quantizePosition(point.position.y, static_cast<float>(chunkSizeY)),
        .z = quantizePosition(point.position.z, static_cast<float>(chunkSizeZ + 1)),
        .material = static_cast<std::uint8_t>(material),
        .normalX = quantizeNormal(normal.x),
        .normalY = quantizeNormal(normal.y),
        .normalZ = quantizeNormal(normal.z),
    };
}

SurfacePoint interpolate(const SurfaceSample& inside, const SurfaceSample& outside) {
    const float denominator = inside.density - outside.density;
    const float amount = std::abs(denominator) > 0.000001F ? inside.density / denominator : 0.5F;
    return {
        inside.position + (outside.position - inside.position) * amount,
        normalize(inside.outwardNormal * (1.0F - amount) + outside.outwardNormal * amount),
    };
}

bool appendTriangle(ChunkMesh& mesh, std::vector<Vertex>& vertices,
                    SurfacePoint first, SurfacePoint second, SurfacePoint third, Block material) {
    if (mesh.vertexCount() + 3 > Mesher::maximumVerticesPerChunk) {
        mesh.capacityExceeded = true;
        return false;
    }
    Vec3 faceNormal = normalize(cross(second.position - first.position, third.position - first.position));
    Vec3 desiredNormal = normalize(first.normal + second.normal + third.normal);
    if (length(desiredNormal) <= 0.000001F) desiredNormal = faceNormal;
    if (dot(faceNormal, desiredNormal) < 0.0F) {
        std::swap(second, third);
        faceNormal = faceNormal * -1.0F;
    }
    if (length(first.normal) <= 0.000001F) first.normal = faceNormal;
    if (length(second.normal) <= 0.000001F) second.normal = faceNormal;
    if (length(third.normal) <= 0.000001F) third.normal = faceNormal;
    vertices.push_back(makeVertex(first, material));
    vertices.push_back(makeVertex(second, material));
    vertices.push_back(makeVertex(third, material));
    return true;
}

bool appendWaterSurface(const Chunk& chunk, ChunkMesh& mesh) {
    const Vec3 upward{0.0F, 1.0F, 0.0F};
    for (int y = 0; y < chunkSizeY; ++y) {
        for (int z = 0; z < chunkSizeZ; ++z) {
            for (int x = 0; x < chunkSizeX; ++x) {
                if (chunk.get(x, y, z) != Block::water ||
                    (y < chunkSizeY - 1 && chunk.get(x, y + 1, z) == Block::water)) continue;
                const float surfaceY = static_cast<float>(y + 1);
                const SurfacePoint p00{{static_cast<float>(x), surfaceY, static_cast<float>(z)}, upward};
                const SurfacePoint p10{{static_cast<float>(x + 1), surfaceY, static_cast<float>(z)}, upward};
                const SurfacePoint p11{{static_cast<float>(x + 1), surfaceY, static_cast<float>(z + 1)}, upward};
                const SurfacePoint p01{{static_cast<float>(x), surfaceY, static_cast<float>(z + 1)}, upward};
                if (!appendTriangle(mesh, mesh.waterVertices, p00, p11, p10, Block::water) ||
                    !appendTriangle(mesh, mesh.waterVertices, p00, p01, p11, Block::water)) return false;
            }
        }
    }
    return true;
}

} // namespace

ChunkMesh Mesher::build(const Chunk& chunk, const World& world, MeshDetail detail) const {
    ChunkMesh mesh;
    buildInto(chunk, world, mesh, detail);
    return mesh;
}

void Mesher::buildInto(const Chunk& chunk, const World& world, ChunkMesh& mesh, MeshDetail detail) const {
    mesh.opaqueVertices.clear();
    mesh.caveVertices.clear();
    mesh.waterVertices.clear();
    mesh.capacityExceeded = false;
    if (mesh.opaqueVertices.capacity() < 32'768) mesh.opaqueVertices.reserve(32'768);
    if (mesh.caveVertices.capacity() < 65'536) mesh.caveVertices.reserve(65'536);
    if (mesh.waterVertices.capacity() < 3'072) mesh.waterVertices.reserve(3'072);

    const ChunkCoord coordinate = chunk.coordinate();
    const int originX = coordinate.x * chunkSizeX;
    const int originZ = coordinate.z * chunkSizeZ;
    if (detail == MeshDetail::distantHeightfield) {
        static_assert(chunkSizeX % distantCellSize == 0 && chunkSizeZ % distantCellSize == 0);
        constexpr int pointCountX = chunkSizeX / distantCellSize + 1;
        constexpr int pointCountZ = chunkSizeZ / distantCellSize + 1;
        std::array<std::pair<SurfacePoint, Block>, pointCountX * pointCountZ> points{};
        auto heightPoint = [&](int x, int z) {
            const int worldX = originX + x;
            const int worldZ = originZ + z;
            const float height = world.surfaceHeightValueAt(worldX, worldZ);
            const float left = world.surfaceHeightValueAt(worldX - 1, worldZ);
            const float right = world.surfaceHeightValueAt(worldX + 1, worldZ);
            const float back = world.surfaceHeightValueAt(worldX, worldZ - 1);
            const float front = world.surfaceHeightValueAt(worldX, worldZ + 1);
            return std::pair{
                SurfacePoint{{static_cast<float>(x) + 0.5F, height + 1.0F,
                              static_cast<float>(z) + 0.5F},
                             normalize({left - right, 2.0F, back - front})},
                Block::terrainBlend,
            };
        };
        for (int pointZ = 0; pointZ < pointCountZ; ++pointZ) {
            for (int pointX = 0; pointX < pointCountX; ++pointX) {
                points[static_cast<std::size_t>(pointX + pointCountX * pointZ)] =
                    heightPoint(pointX * distantCellSize, pointZ * distantCellSize);
            }
        }
        auto point = [&](int pointX, int pointZ) -> const auto& {
            return points[static_cast<std::size_t>(pointX + pointCountX * pointZ)];
        };
        for (int z = 0; z < chunkSizeZ; z += distantCellSize) {
            for (int x = 0; x < chunkSizeX; x += distantCellSize) {
                const int pointX = x / distantCellSize;
                const int pointZ = z / distantCellSize;
                const auto& [p00, m00] = point(pointX, pointZ);
                const auto& [p10, m10] = point(pointX + 1, pointZ);
                const auto& [p11, m11] = point(pointX + 1, pointZ + 1);
                const auto& [p01, m01] = point(pointX, pointZ + 1);
                (void)m10;
                (void)m01;
                if (!appendTriangle(mesh, mesh.opaqueVertices, p00, p11, p10, m11) ||
                    !appendTriangle(mesh, mesh.opaqueVertices, p00, p01, p11, m00)) return;
            }
        }
        constexpr float skirtDepth = 8.0F;
        auto appendSkirt = [&](const auto& first, const auto& second, Vec3 outward) {
            SurfacePoint topFirst = first.first;
            SurfacePoint topSecond = second.first;
            topFirst.normal = topSecond.normal = outward;
            SurfacePoint bottomFirst = topFirst;
            SurfacePoint bottomSecond = topSecond;
            bottomFirst.position.y = std::max(0.0F, bottomFirst.position.y - skirtDepth);
            bottomSecond.position.y = std::max(0.0F, bottomSecond.position.y - skirtDepth);
            return appendTriangle(mesh, mesh.opaqueVertices, topFirst, bottomSecond, topSecond, first.second) &&
                   appendTriangle(mesh, mesh.opaqueVertices, topFirst, bottomFirst, bottomSecond, first.second);
        };
        for (int index = 0; index + 1 < pointCountZ; ++index) {
            if (!appendSkirt(point(0, index), point(0, index + 1), {-1.0F, 0.0F, 0.0F}) ||
                !appendSkirt(point(pointCountX - 1, index + 1), point(pointCountX - 1, index),
                             {1.0F, 0.0F, 0.0F})) return;
        }
        for (int index = 0; index + 1 < pointCountX; ++index) {
            if (!appendSkirt(point(index + 1, 0), point(index, 0), {0.0F, 0.0F, -1.0F}) ||
                !appendSkirt(point(index, pointCountZ - 1), point(index + 1, pointCountZ - 1),
                             {0.0F, 0.0F, 1.0F})) return;
        }
        appendWaterSurface(chunk, mesh);
        return;
    }

    std::array<Block, fieldSampleCount> field{};
    std::array<float, fieldSizeX * fieldSizeZ> surfaceField{};
    auto fieldIndex = [](int x, int y, int z) {
        return static_cast<std::size_t>(
            (x - fieldMinimumX) + fieldSizeX *
            ((z - fieldMinimumZ) + fieldSizeZ * (y - fieldMinimumY)));
    };
    auto surfaceIndex = [](int x, int z) {
        return static_cast<std::size_t>((x - fieldMinimumX) +
                                        fieldSizeX * (z - fieldMinimumZ));
    };
    for (int z = fieldMinimumZ; z <= fieldMaximumZ; ++z) {
        for (int x = fieldMinimumX; x <= fieldMaximumX; ++x) {
            surfaceField[surfaceIndex(x, z)] = world.surfaceHeightValueAt(originX + x, originZ + z);
        }
    }
    for (int y = fieldMinimumY; y <= fieldMaximumY; ++y) {
        for (int z = fieldMinimumZ; z <= fieldMaximumZ; ++z) {
            for (int x = fieldMinimumX; x <= fieldMaximumX; ++x) {
                field[fieldIndex(x, y, z)] = world.blockAt(originX + x, y, originZ + z);
            }
        }
    }
    auto sampleBlock = [&](int x, int y, int z) { return field[fieldIndex(x, y, z)]; };
    auto rawDensity = [&](int x, int y, int z) { return solid(sampleBlock(x, y, z)) ? 1.0F : -1.0F; };
    auto density = [&](int x, int y, int z) {
        const Block block = sampleBlock(x, y, z);
        const float surfaceHeight = surfaceField[surfaceIndex(x, z)];
        const float signedSurfaceDistance = surfaceHeight + 0.5F - static_cast<float>(y);
        const bool feature = block == Block::wood || block == Block::leaves ||
                             block == Block::brick || block == Block::cactus;
        if (!feature && static_cast<float>(y) >= surfaceHeight - 6.0F) {
            if (solid(block)) return std::clamp(signedSurfaceDistance, 0.06F, 1.0F);
            // Air below the nominal surface is an intentional cave mouth or opening.
            if (signedSurfaceDistance >= 0.0F) return -1.0F;
            return std::clamp(signedSurfaceDistance, -1.0F, -0.06F);
        }
        const float center = rawDensity(x, y, z) * 0.70F;
        const float neighbors = rawDensity(x - 1, y, z) + rawDensity(x + 1, y, z) +
                                rawDensity(x, y - 1, z) + rawDensity(x, y + 1, z) +
                                rawDensity(x, y, z - 1) + rawDensity(x, y, z + 1);
        return center + neighbors * 0.05F;
    };
    auto makeSample = [&](int x, int y, int z) {
        const Vec3 outward{
            density(x - 1, y, z) - density(x + 1, y, z),
            density(x, y - 1, z) - density(x, y + 1, z),
            density(x, y, z - 1) - density(x, y, z + 1),
        };
        return SurfaceSample{
            {static_cast<float>(x) + 0.5F, static_cast<float>(y) + 0.5F,
             static_cast<float>(z) + 0.5F},
            normalize(outward), density(x, y, z), sampleBlock(x, y, z),
        };
    };

    std::array<SurfaceSample, 8> samples{};
    for (int y = -1; y < chunkSizeY; ++y) {
        for (int z = 0; z < chunkSizeZ; ++z) {
            for (int x = 0; x < chunkSizeX; ++x) {
                for (std::size_t corner = 0; corner < cubeCorners.size(); ++corner) {
                    const auto offset = cubeCorners[corner];
                    samples[corner] = makeSample(x + offset[0], y + offset[1], z + offset[2]);
                }
                for (const auto tetrahedron : tetrahedra) {
                    std::array<int, 4> inside{};
                    std::array<int, 4> outside{};
                    int insideCount{};
                    int outsideCount{};
                    Block material = Block::stone;
                    int materialScore = std::numeric_limits<int>::min();
                    for (const int corner : tetrahedron) {
                        if (samples[corner].density > 0.0F) {
                            inside[insideCount++] = corner;
                            const int score = static_cast<int>(samples[corner].position.y) * 16 +
                                              materialPriority(samples[corner].block);
                            if (score > materialScore) {
                                materialScore = score;
                                material = samples[corner].block;
                            }
                        } else {
                            outside[outsideCount++] = corner;
                        }
                    }
                    if (insideCount == 0 || insideCount == 4) continue;
                    std::vector<Vertex>& vertices = caveMaterial(material)
                                                        ? mesh.caveVertices : mesh.opaqueVertices;
                    if (insideCount == 1) {
                        if (!appendTriangle(mesh, vertices,
                                            interpolate(samples[inside[0]], samples[outside[0]]),
                                            interpolate(samples[inside[0]], samples[outside[1]]),
                                            interpolate(samples[inside[0]], samples[outside[2]]), material)) return;
                    } else if (insideCount == 3) {
                        if (!appendTriangle(mesh, vertices,
                                            interpolate(samples[inside[0]], samples[outside[0]]),
                                            interpolate(samples[inside[1]], samples[outside[0]]),
                                            interpolate(samples[inside[2]], samples[outside[0]]), material)) return;
                    } else {
                        const SurfacePoint a = interpolate(samples[inside[0]], samples[outside[0]]);
                        const SurfacePoint b = interpolate(samples[inside[0]], samples[outside[1]]);
                        const SurfacePoint c = interpolate(samples[inside[1]], samples[outside[0]]);
                        const SurfacePoint d = interpolate(samples[inside[1]], samples[outside[1]]);
                        if (!appendTriangle(mesh, vertices, a, b, d, material) ||
                            !appendTriangle(mesh, vertices, a, d, c, material)) return;
                    }
                }
            }
        }
    }

    appendWaterSurface(chunk, mesh);
}

} // namespace eager
