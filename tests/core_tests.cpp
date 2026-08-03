#include "camera.hpp"
#include "command_console.hpp"
#include "mesh_arena.hpp"
#include "math.hpp"
#include "mesher.hpp"
#include "noise.hpp"
#include "terrain_generator.hpp"
#include "voxel.hpp"
#include "visibility.hpp"
#include "world.hpp"
#include "weather.hpp"

#include <cassert>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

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

    MeshArenaAllocator arena(1'024, 8);
    const auto firstArenaBlock = arena.allocate(100, 64);
    const auto secondArenaBlock = arena.allocate(100, 64);
    assert(firstArenaBlock && firstArenaBlock->offset == 0);
    assert(secondArenaBlock && secondArenaBlock->offset == 128);
    assert(arena.bytesInUse() == 200);
    arena.release(*firstArenaBlock);
    const auto reusedArenaBlock = arena.allocate(48, 16);
    assert(reusedArenaBlock && reusedArenaBlock->offset == 0);
    arena.release(*reusedArenaBlock);
    arena.release(*secondArenaBlock);
    assert(arena.bytesInUse() == 0);
    assert(arena.freeBlockCount() == 1);
    assert(arena.largestFreeBlock() == arena.capacity());

    const VisibilityCuller unitCuller(Mat4::identity(), {0.0F, 0.0F, 0.0F}, 10.0F);
    assert(unitCuller.classify({{-0.5F, -0.5F, -0.5F}, {0.5F, 0.5F, 0.5F}}) == CullResult::visible);
    assert(unitCuller.classify({{2.0F, -0.5F, -0.5F}, {3.0F, 0.5F, 0.5F}}) == CullResult::frustum);
    assert(unitCuller.classify({{-0.5F, -0.5F, -0.8F}, {0.5F, 0.5F, -0.2F}}) == CullResult::frustum);
    const VisibilityCuller shortCuller(Mat4::identity(), {0.0F, 0.0F, 0.0F}, 1.0F);
    assert(shortCuller.classify({{3.0F, -0.5F, -0.5F}, {4.0F, 0.5F, 0.5F}}) == CullResult::distance);

    const Mat4 vulkanProjection = perspective(radians(90.0F), 1.0F, 0.1F, 100.0F);
    const float nearClipZ = vulkanProjection.values[10] * -0.1F + vulkanProjection.values[14];
    const float nearClipW = vulkanProjection.values[11] * -0.1F;
    const float farClipZ = vulkanProjection.values[10] * -100.0F + vulkanProjection.values[14];
    const float farClipW = vulkanProjection.values[11] * -100.0F;
    assert(nearlyEqual(nearClipZ / nearClipW, 0.0F));
    assert(nearlyEqual(farClipZ / farClipW, 1.0F));

    CommandConsole console;
    console.open();
    for (const char character : std::string_view{"weather rain"}) {
        console.insert(character);
    }
    console.backspace();
    console.insert('n');
    assert(console.text() == "/weather rain");
    console.submit();
    assert(console.hasSubmission());
    const ParsedCommand rainCommand = parseCommand(console.submission());
    assert(rainCommand.valid() && rainCommand.kind == CommandKind::weather);
    assert(rainCommand.weather == WeatherCommand::rain);
    console.clearSubmission();
    console.open();
    console.historyPrevious();
    assert(console.text() == "/weather rain");
    console.historyNext();
    assert(console.text() == "/");
    console.cancel();
    assert(!console.active());
    assert(parseCommand("/weather").weather == WeatherCommand::query);
    assert(parseCommand(" /WEATHER AUTO ").weather == WeatherCommand::automatic);
    assert(parseCommand("/help").kind == CommandKind::help);
    assert(!parseCommand("/weather hail").valid());
    console.open();
    for (std::size_t index = 0; index < CommandConsole::maximumCommandLength + 20; ++index) {
        console.insert('x');
    }
    assert(console.text().size() == CommandConsole::maximumCommandLength);
    console.cancel();
    console.setFeedback("Weather set to rain.", 15.0);
    assert(!console.feedback(14.9).empty());
    assert(console.feedback(15.1).empty());

    WeatherSystem weatherA(123U, 0.0);
    WeatherSystem weatherB(123U, 0.0);
    assert(weatherA.mode() == WeatherMode::automatic);
    assert(weatherA.targetWeather() == WeatherType::clear);
    weatherA.setManual(WeatherType::rain, 1.0);
    weatherA.update(3.5, 2.5F, Biome::plains);
    assert(weatherA.mode() == WeatherMode::manual);
    assert(nearlyEqual(weatherA.renderState().rainIntensity, 0.74F));
    weatherA.setAutomatic(4.0, Biome::tundra);
    weatherB.setAutomatic(4.0, Biome::tundra);
    assert(weatherA.mode() == WeatherMode::automatic);
    assert(weatherA.targetWeather() == weatherB.targetWeather());
    for (int cycle = 1; cycle <= 12; ++cycle) {
        const double time = 4.0 + static_cast<double>(cycle * 301);
        weatherA.update(time, 1.0F, Biome::forest);
        weatherB.update(time, 1.0F, Biome::forest);
        assert(weatherA.targetWeather() == weatherB.targetWeather());
    }
    const WeatherRenderState automaticState = weatherA.renderState();
    assert(automaticState.rainIntensity >= 0.0F && automaticState.rainIntensity <= 1.0F);
    assert(automaticState.snowIntensity >= 0.0F && automaticState.snowIntensity <= 1.0F);
    assert(automaticState.fogIntensity >= 0.0F && automaticState.fogIntensity <= 1.0F);
    WeatherSystem stormWeather(999U, 0.0);
    stormWeather.setManual(WeatherType::storm, 0.0);
    bool observedLightning = false;
    for (int tick = 0; tick <= 300; ++tick) {
        const double time = static_cast<double>(tick) * 0.1;
        stormWeather.update(time, 0.1F, Biome::plains);
        observedLightning = observedLightning || stormWeather.renderState().lightning > 0.0F;
    }
    assert(observedLightning);
    static_assert(WeatherSystem::rainParticleCapacity == 2'048);
    static_assert(WeatherSystem::snowParticleCapacity == 3'072);
    static_assert(WeatherSystem::stormParticleCapacity == 4'096);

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
    static_assert(sizeof(Vertex) == 10);

    TerrainGenerator generator(42U);
    TerrainGenerator repeatedGenerator(42U);
    std::size_t fractionalHeightSamples = 0;
    float maximumErosion = 0.0F;
    std::size_t erodedSamples = 0;
    for (int z = -2048; z <= 2048; z += 48) {
        for (int x = -2048; x <= 2048; x += 48) {
            const float erosion = generator.erosionAt(x, z);
            assert(erosion >= 0.0F && erosion <= 20.0F);
            assert(nearlyEqual(erosion, repeatedGenerator.erosionAt(x, z)));
            maximumErosion = std::max(maximumErosion, erosion);
            erodedSamples += erosion >= 2.0F;
            const float smoothHeight = generator.surfaceHeightValue(x, z);
            assert(generator.surfaceHeight(x, z) == static_cast<int>(std::round(smoothHeight)));
            fractionalHeightSamples += std::abs(smoothHeight - std::round(smoothHeight)) > 0.02F;
        }
    }
    assert(maximumErosion >= 8.0F);
    assert(erodedSamples > 0);
    assert(fractionalHeightSamples > 100);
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

    int openingX = 0;
    int openingZ = 0;
    int openingDepth = 0;
    for (int z = -320; z <= 320 && openingDepth == 0; ++z) {
        for (int x = -320; x <= 320; ++x) {
            const int candidateDepth = generator.caveOpeningDepthAt(x, z);
            if (candidateDepth > openingDepth && generator.surfaceHeight(x, z) > TerrainGenerator::seaLevel + 4) {
                openingX = x;
                openingZ = z;
                openingDepth = candidateDepth;
            }
        }
    }
    assert(openingDepth >= 24);
    Chunk openingChunk({floorDivide(openingX, chunkSizeX), floorDivide(openingZ, chunkSizeZ)});
    generator.populate(openingChunk);
    const int openingSurface = generator.surfaceHeight(openingX, openingZ);
    const int openingLocalX = positiveModulo(openingX, chunkSizeX);
    const int openingLocalZ = positiveModulo(openingZ, chunkSizeZ);
    assert(openingChunk.get(openingLocalX, openingSurface, openingLocalZ) == Block::air);
    assert(openingChunk.get(openingLocalX, openingSurface - openingDepth / 2, openingLocalZ) == Block::air);

    std::size_t deepCaveAir = 0;
    for (int y = 4; y < 48; ++y) {
        for (int z = 0; z < chunkSizeZ; ++z) {
            for (int x = 0; x < chunkSizeX; ++x) {
                deepCaveAir += chunk.get(x, y, z) == Block::air;
            }
        }
    }
    assert(deepCaveAir > 0);

    bool foundCaveBiome[4]{};
    for (int y : {16, 48, 96, 144}) {
        for (int z = -1024; z <= 1024; z += 64) {
            for (int x = -1024; x <= 1024; x += 64) {
                foundCaveBiome[static_cast<int>(generator.caveBiomeAt(x, y, z))] = true;
            }
        }
    }
    assert(foundCaveBiome[static_cast<int>(CaveBiome::limestone)]);
    assert(foundCaveBiome[static_cast<int>(CaveBiome::lush)]);
    assert(foundCaveBiome[static_cast<int>(CaveBiome::crystal)]);
    assert(foundCaveBiome[static_cast<int>(CaveBiome::volcanic)]);
    std::size_t caveBiomeBlocks = 0;
    for (const Block block : chunk.voxels()) {
        caveBiomeBlocks += block == Block::limestone || block == Block::caveMoss ||
                           block == Block::crystal || block == Block::basalt;
    }
    assert(caveBiomeBlocks > 0);

    bool foundBiome[5]{};
    for (int z = -1200; z <= 1200; z += 80) {
        for (int x = -1200; x <= 1200; x += 80) {
            foundBiome[static_cast<int>(generator.biomeAt(x, z))] = true;
        }
    }
    assert(foundBiome[static_cast<int>(Biome::plains)]);
    assert(foundBiome[static_cast<int>(Biome::forest)]);
    assert(foundBiome[static_cast<int>(Biome::desert)]);
    assert(foundBiome[static_cast<int>(Biome::tundra)]);
    assert(foundBiome[static_cast<int>(Biome::alpine)]);

    std::size_t alpineSamples = 0;
    std::size_t terrainSamples = 0;
    int highestSurface = 0;
    int highestX = 0;
    int highestZ = 0;
    for (int z = -4096; z <= 4096; z += 96) {
        for (int x = -4096; x <= 4096; x += 96) {
            alpineSamples += generator.biomeAt(x, z) == Biome::alpine;
            const int sampledHeight = generator.surfaceHeight(x, z);
            if (sampledHeight > highestSurface) {
                highestSurface = sampledHeight;
                highestX = x;
                highestZ = z;
            }
            ++terrainSamples;
        }
    }
    const float alpineRatio = static_cast<float>(alpineSamples) / static_cast<float>(terrainSamples);
    assert(alpineRatio >= 0.15F && alpineRatio <= 0.40F);
    assert(highestSurface >= 180 && highestSurface < 246);

    Chunk mountainChunk({floorDivide(highestX, chunkSizeX), floorDivide(highestZ, chunkSizeZ)});
    generator.populate(mountainChunk);
    const int mountainLocalX = positiveModulo(highestX, chunkSizeX);
    const int mountainLocalZ = positiveModulo(highestZ, chunkSizeZ);
    const Block mountainTop = mountainChunk.get(mountainLocalX, highestSurface, mountainLocalZ);
    assert(mountainTop == Block::snow || mountainTop == Block::stone);
    std::size_t mountainCaveAir = 0;
    for (int y = 4; y < 140; ++y) {
        for (int z = 0; z < chunkSizeZ; ++z) {
            for (int x = 0; x < chunkSizeX; ++x) {
                mountainCaveAir += mountainChunk.get(x, y, z) == Block::air;
            }
        }
    }
    assert(mountainCaveAir > 0);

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
    assert(world.surfaceHeightAt(0, 0) == generator.surfaceHeight(0, 0));
    assert(world.biomeAt(0, 0) == generator.biomeAt(0, 0));
    assert(world.caveBiomeAt(0, 24, 0) == generator.caveBiomeAt(0, 24, 0));
    const ChunkMesh generatedCaveMesh = Mesher{}.build(*world.findChunk({0, 0}), world);
    assert(!generatedCaveMesh.caveVertices.empty());
    bool foundContinuousSurfaceVertex = false;
    for (const Vertex& vertex : generatedCaveMesh.opaqueVertices) {
        foundContinuousSurfaceVertex = foundContinuousSurfaceVertex || vertex.y % 8 != 0;
    }
    assert(foundContinuousSurfaceVertex);

    World seamWorld(42U, 1);
    seamWorld.update({8.0F, 80.0F, 8.0F}, 100);
    const Chunk* seamLeftChunk = seamWorld.findChunk({0, 0});
    const Chunk* seamRightChunk = seamWorld.findChunk({1, 0});
    assert(seamLeftChunk != nullptr && seamRightChunk != nullptr);
    const ChunkMesh seamLeft = Mesher{}.build(*seamLeftChunk, seamWorld);
    const ChunkMesh seamRight = Mesher{}.build(*seamRightChunk, seamWorld);
    auto boundaryPoints = [](const ChunkMesh& mesh, std::uint16_t boundaryX) {
        std::set<std::pair<std::uint16_t, std::uint16_t>> points;
        auto collect = [&](const std::vector<Vertex>& vertices) {
            for (const Vertex& vertex : vertices) {
                if (vertex.x == boundaryX) points.emplace(vertex.y, vertex.z);
            }
        };
        collect(mesh.opaqueVertices);
        collect(mesh.caveVertices);
        return points;
    };
    const auto leftBoundary = boundaryPoints(seamLeft, static_cast<std::uint16_t>((chunkSizeX * 16) + 8));
    const auto rightBoundary = boundaryPoints(seamRight, 8);
    assert(!leftBoundary.empty());
    assert(leftBoundary == rightBoundary);

    world.update({static_cast<float>(chunkSizeX * 10), 70.0F, 0.0F}, 100);
    assert(world.chunks().size() == 25);
    assert(world.findChunk({0, 0}) == nullptr);
    assert((world.center() == ChunkCoord{10, 0}));

    World maximumDistanceWorld(1U, 20);
    assert(maximumDistanceWorld.maximumChunkCount() == 1'681);
    assert(maximumDistanceWorld.maximumChunkCount() * voxelsPerChunk < 106ULL * 1024ULL * 1024ULL);

    World defaultDistanceWorld(1U);
    assert(defaultDistanceWorld.maximumChunkCount() == 1'681);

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
    assert(solidMesh.triangleCount() > 12);
    assert(solidMesh.opaqueVertices.size() % 3 == 0);
    assert(solidMesh.caveVertices.empty());
    assert(solidMesh.waterVertices.empty());
    bool foundNearMaximumHeightVertex = false;
    bool foundFractionalVertex = false;
    bool foundSlopedNormal = false;
    for (const Vertex& vertex : solidMesh.opaqueVertices) {
        foundNearMaximumHeightVertex = foundNearMaximumHeightVertex || vertex.y >= (chunkSizeY - 1) * 16;
        foundFractionalVertex = foundFractionalVertex || vertex.x % 16 != 0 || vertex.y % 16 != 0 ||
                                vertex.z % 16 != 0;
        const int nonzeroNormalComponents = (vertex.normalX != 0) + (vertex.normalY != 0) +
                                            (vertex.normalZ != 0);
        foundSlopedNormal = foundSlopedNormal || nonzeroNormalComponents >= 2;
    }
    assert(foundNearMaximumHeightVertex);
    assert(foundFractionalVertex);
    assert(foundSlopedNormal);
    const ChunkMesh repeatedSolidMesh = Mesher{}.build(*solidChunk, meshWorld);
    assert(repeatedSolidMesh.opaqueVertices == solidMesh.opaqueVertices);

    const ChunkMesh distantMesh = Mesher{}.build(*solidChunk, meshWorld, MeshDetail::distantHeightfield);
    assert(!distantMesh.capacityExceeded);
    const std::size_t distantCells = static_cast<std::size_t>(chunkSizeX / Mesher::distantCellSize) *
                                     static_cast<std::size_t>(chunkSizeZ / Mesher::distantCellSize);
    const std::size_t skirtSegments = static_cast<std::size_t>(
        (chunkSizeX / Mesher::distantCellSize + chunkSizeZ / Mesher::distantCellSize) * 2);
    assert(distantMesh.opaqueVertices.size() == (distantCells + skirtSegments) * 6);
    assert(distantMesh.waterVertices.empty());
    assert(distantMesh.caveVertices.empty());
    assert(distantMesh.opaqueVertices.front().x % 16 == 8);
    for (const Vertex& vertex : distantMesh.opaqueVertices) {
        assert(vertex.material == static_cast<std::uint8_t>(Block::terrainBlend));
    }
    std::uint16_t minimumBoundaryY = std::numeric_limits<std::uint16_t>::max();
    std::uint16_t maximumBoundaryY = 0;
    for (const Vertex& vertex : distantMesh.opaqueVertices) {
        if (vertex.x != 8) continue;
        minimumBoundaryY = std::min(minimumBoundaryY, vertex.y);
        maximumBoundaryY = std::max(maximumBoundaryY, vertex.y);
    }
    assert(maximumBoundaryY - minimumBoundaryY >= 8 * 16);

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
    assert(waterMesh.caveVertices.empty());
    assert(waterMesh.waterVertices.size() == 6);
    assert(waterMesh.triangleCount() == 2);
    return 0;
}
