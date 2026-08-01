#pragma once

#include "camera.hpp"
#include "gl_api.hpp"
#include "mesher.hpp"
#include "voxel.hpp"

#include <cstddef>
#include <unordered_map>

namespace eager {

class World;

class Renderer {
public:
    static constexpr std::size_t gpuMeshBudgetBytes = 128ULL * 1024ULL * 1024ULL;

    Renderer();
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void updateMeshes(World& world, int meshBuildBudget = 2);
    void render(const World& world, const Camera& camera, int framebufferWidth, int framebufferHeight);

    [[nodiscard]] std::size_t gpuMeshBytes() const { return gpuMeshBytes_; }
    [[nodiscard]] std::size_t meshCount() const { return meshes_.size(); }

private:
    struct GpuMesh {
        GLuint vao{};
        GLuint vbo{};
        GLsizei vertexCount{};
        std::size_t bytes{};
    };

    [[nodiscard]] GLuint compileProgram() const;
    void upload(ChunkCoord coordinate, const ChunkMesh& mesh);
    void erase(ChunkCoord coordinate);

    GLuint program_{};
    GLint viewProjectionLocation_{-1};
    GLint chunkOriginLocation_{-1};
    std::unordered_map<ChunkCoord, GpuMesh, ChunkCoordHash> meshes_;
    std::size_t gpuMeshBytes_{};
    Mesher mesher_;
    ChunkMesh scratchMesh_;
};

} // namespace eager
