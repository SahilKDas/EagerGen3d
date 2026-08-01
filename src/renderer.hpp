#pragma once

#include "camera.hpp"
#include "command_console.hpp"
#include "gl_api.hpp"
#include "mesher.hpp"
#include "voxel.hpp"
#include "visibility.hpp"
#include "weather.hpp"

#include <cstddef>
#include <unordered_map>
#include <vector>

namespace eager {

class World;

class Renderer {
public:
    static constexpr std::size_t gpuMeshBudgetBytes = 128ULL * 1024ULL * 1024ULL;
    static constexpr std::size_t maximumWeatherVertices = WeatherSystem::stormParticleCapacity * 2;
    static constexpr std::size_t maximumUiVertices = 12'000;
    static constexpr std::size_t effectsCpuGpuBudgetBytes = 512ULL * 1024ULL;

    struct VisibilityStats {
        std::size_t residentChunks{};
        std::size_t visibleChunks{};
        std::size_t distanceCulledChunks{};
        std::size_t frustumCulledChunks{};
        std::size_t drawCalls{};
    };

    Renderer();
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void updateMeshes(World& world, const Vec3& cameraPosition, int meshBuildBudget = 4);
    void render(const World& world, const Camera& camera, const WeatherRenderState& weather,
                const CommandConsole& console, int framebufferWidth, int framebufferHeight);

    [[nodiscard]] std::size_t gpuMeshBytes() const { return gpuMeshBytes_; }
    [[nodiscard]] std::size_t meshCount() const { return meshes_.size(); }
    [[nodiscard]] const VisibilityStats& visibilityStats() const { return visibilityStats_; }

private:
    struct WeatherVertex {
        float x{};
        float y{};
        float z{};
        float alpha{};
    };

    struct UiVertex {
        float x{};
        float y{};
    };

    struct GpuBuffer {
        GLuint vao{};
        GLuint vbo{};
        GLsizei vertexCount{};
        std::size_t bytes{};
    };

    struct GpuMesh {
        GpuBuffer opaque;
        GpuBuffer water;

        [[nodiscard]] std::size_t bytes() const { return opaque.bytes + water.bytes; }
    };

    [[nodiscard]] GLuint compileProgram() const;
    void upload(ChunkCoord coordinate, const ChunkMesh& mesh);
    void uploadBuffer(GpuBuffer& destination, const std::vector<Vertex>& vertices);
    void deleteBuffer(GpuBuffer& buffer);
    void erase(ChunkCoord coordinate);
    void createEffectsResources();
    void renderWeather(const Camera& camera, const Mat4& viewProjection,
                       const WeatherRenderState& weather, float currentTime);
    void renderOverlay(const CommandConsole& console, int width, int height, double currentTime);

    GLuint program_{};
    GLint viewProjectionLocation_{-1};
    GLint chunkOriginLocation_{-1};
    GLint cameraPositionLocation_{-1};
    GLint timeLocation_{-1};
    GLint fogIntensityLocation_{-1};
    GLint darknessLocation_{-1};
    GLint lightningLocation_{-1};
    GLint windIntensityLocation_{-1};
    GLint renderFogStartLocation_{-1};
    GLint renderFogEndLocation_{-1};
    GLuint weatherProgram_{};
    GLuint weatherVao_{};
    GLuint weatherVbo_{};
    GLint weatherViewProjectionLocation_{-1};
    GLint weatherPointSizeLocation_{-1};
    GLint weatherKindLocation_{-1};
    GLuint uiProgram_{};
    GLuint uiVao_{};
    GLuint uiVbo_{};
    GLint uiScreenSizeLocation_{-1};
    GLint uiPointSizeLocation_{-1};
    GLint uiColorLocation_{-1};
    std::unordered_map<ChunkCoord, GpuMesh, ChunkCoordHash> meshes_;
    std::vector<ChunkCoord> waterDrawOrder_;
    std::vector<ChunkCoord> meshBuildOrder_;
    std::vector<ChunkCoord> visibleDrawOrder_;
    std::size_t gpuMeshBytes_{};
    Mesher mesher_;
    ChunkMesh scratchMesh_;
    std::vector<WeatherVertex> weatherVertices_;
    std::vector<UiVertex> uiVertices_;
    VisibilityStats visibilityStats_;
};

static_assert(2 * (Renderer::maximumWeatherVertices * 16 + Renderer::maximumUiVertices * 8) <=
              Renderer::effectsCpuGpuBudgetBytes);

} // namespace eager
