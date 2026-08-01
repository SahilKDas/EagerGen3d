#include "camera.hpp"
#include "math.hpp"
#include "mesher.hpp"
#include "noise.hpp"
#include "terrain_generator.hpp"
#include "voxel.hpp"
#include "world.hpp"

#include <cassert>
#include <cmath>

namespace {
bool nearlyEqual(float a, float b, float tolerance = 0.0001F) {
    return std::abs(a - b) <= tolerance;
}
}

int main() {
    using namespace eager;
    assert(nearlyEqual(length(Vec3{3.0F, 4.0F, 0.0F}), 5.0F));
    assert(nearlyEqual(dot(Vec3{1, 0, 0}, Vec3{0, 1, 0}), 0.0F));

    Camera camera({0.0F, 0.0F, 0.0F});
    camera.rotate(0.0F, 2000.0F);
    assert(nearlyEqual(camera.pitch(), 89.0F));
    camera.move(MovementInput{.forward = 1.0F}, 1.0F);
    assert(nearlyEqual(length(camera.position()), 22.0F));

    const Mat4 identity = Mat4::identity();
    const Mat4 combined = identity * identity;
    assert(combined.values == identity.values);

    const SimplexNoise noiseA(12345U);
    const SimplexNoise noiseB(12345U);
    const SimplexNoise noiseC(54321U);
    assert(nearlyEqual(noiseA.sample2D(1.25F, -3.5F), noiseB.sample2D(1.25F, -3.5F)));
    assert(!nearlyEqual(noiseA.sample3D(4.125F, 5.25F, 6.5F),
                        noiseC.sample3D(4.125F, 5.25F, 6.5F)));

    assert(floorDivide(-1, 16) == -1);
    assert(floorDivide(-16, 16) == -1);
    assert(floorDivide(-17, 16) == -2);
    assert(positiveModulo(-1, 16) == 15);
    static_assert(chunkSizeY == 256);
    static_assert(voxelsPerChunk == 65'536);
    static_assert(sizeof(Vertex) == 8);

    TerrainGenerator generator(42U);
    Chunk chunk({-1, 2});
    generator.populate(chunk);
    std::size_t solidCount = 0;
    std::size_t airBelowSurface = 0;
    for (int z = 0; z < chunkSizeZ; ++z) {
        for (int x = 0; x < chunkSizeX; ++x) {
            assert(chunk.get(x, 0, z) == Block::stone);
            const int worldX = -chunkSizeX + x;
            const int worldZ = 2 * chunkSizeZ + z;
            const int height = generator.surfaceHeight(worldX, worldZ);
            assert(chunk.get(x, height, z) != Block::air);
            assert(chunk.get(x, height, z) != Block::water);
            for (int y = 1; y < height - 4; ++y) {
                solidCount += chunk.get(x, y, z) != Block::air;
                airBelowSurface += chunk.get(x, y, z) == Block::air;
            }
        }
    }
    assert(solidCount > 0);
    // This deterministic region must contain a carved cave, guarding the carving path.
    assert(airBelowSurface > 0);

    bool foundBiome[4]{};
    for (int z = -1200; z <= 1200; z += 80) {
        for (int x = -1200; x <= 1200; x += 80) {
            foundBiome[static_cast<int>(generator.biomeAt(x, z))] = true;
        }
    }
    assert(foundBiome[static_cast<int>(Biome::plains)]);
    assert(foundBiome[static_cast<int>(Biome::forest)]);
    assert(foundBiome[static_cast<int>(Biome::desert)]);
    assert(foundBiome[static_cast<int>(Biome::tundra)]);

    World featureWorld(42U, 4);
    featureWorld.update({0.0F, 70.0F, 0.0F}, 100);
    std::size_t waterBlocks = 0;
    std::size_t foliageBlocks = 0;
    std::size_t structureBlocks = 0;
    for (const auto& [coordinate, generatedChunk] : featureWorld.chunks()) {
        (void)coordinate;
        for (const Block block : generatedChunk->voxels()) {
            waterBlocks += block == Block::water;
            foliageBlocks += block == Block::wood || block == Block::leaves;
            structureBlocks += block == Block::brick;
        }
    }
    assert(waterBlocks > 0);
    assert(foliageBlocks > 0);
    assert(structureBlocks > 0);

    World world(42U, 2);
    world.update({0.0F, 70.0F, 0.0F}, 100);
    assert(world.chunks().size() == 25);
    assert(world.chunks().size() <= world.maximumChunkCount());
    assert(world.voxelMemoryBytes() == 25 * voxelsPerChunk);
    assert(world.blockAt(0, 0, 0) == Block::stone);

    world.update({static_cast<float>(chunkSizeX * 10), 70.0F, 0.0F}, 100);
    assert(world.chunks().size() == 25);
    assert(world.findChunk({0, 0}) == nullptr);
    assert((world.center() == ChunkCoord{10, 0}));

    World meshWorld(7U, 1);
    meshWorld.update({0.0F, 60.0F, 0.0F}, 1);
    Chunk* solidChunk = meshWorld.findChunk({0, 0});
    assert(solidChunk != nullptr);
    for (int y = 0; y < chunkSizeY; ++y) {
        for (int z = 0; z < chunkSizeZ; ++z) {
            for (int x = 0; x < chunkSizeX; ++x) {
                solidChunk->set(x, y, z, Block::stone);
            }
        }
    }
    const ChunkMesh solidMesh = Mesher{}.build(*solidChunk, meshWorld);
    assert(!solidMesh.capacityExceeded);
    assert(solidMesh.quadCount() == 6);
    assert(solidMesh.opaqueVertices.size() == 36);
    assert(solidMesh.waterVertices.empty());
    bool foundMaximumHeightVertex = false;
    for (const Vertex& vertex : solidMesh.opaqueVertices) {
        foundMaximumHeightVertex = foundMaximumHeightVertex || vertex.y == chunkSizeY;
    }
    assert(foundMaximumHeightVertex);

    for (int y = 0; y < chunkSizeY; ++y) {
        for (int z = 0; z < chunkSizeZ; ++z) {
            for (int x = 0; x < chunkSizeX; ++x) {
                solidChunk->set(x, y, z, Block::air);
            }
        }
    }
    solidChunk->set(8, 40, 8, Block::water);
    const ChunkMesh waterMesh = Mesher{}.build(*solidChunk, meshWorld);
    assert(waterMesh.opaqueVertices.empty());
    assert(waterMesh.waterVertices.size() == 36);
    return 0;
}
