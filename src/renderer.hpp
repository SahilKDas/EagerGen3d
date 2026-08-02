#pragma once

#include "camera.hpp"
#include "command_console.hpp"
#include "mesh_arena.hpp"
#include "mesher.hpp"
#include "voxel.hpp"
#include "visibility.hpp"
#include "weather.hpp"

#include <vulkan/vulkan.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

struct GLFWwindow;

namespace eager {

class World;

class Renderer {
public:
    static constexpr std::size_t gpuMeshBudgetBytes = 128ULL * 1024ULL * 1024ULL;
    static constexpr std::size_t stagingRingBytes = 8ULL * 1024ULL * 1024ULL;
    static constexpr std::size_t maximumWeatherVertices = WeatherSystem::stormParticleCapacity * 2;
    static constexpr std::size_t maximumUiVertices = 12'000;
    static constexpr std::size_t effectsCpuGpuBudgetBytes = 768ULL * 1024ULL;
    static constexpr std::uint32_t framesInFlight = 2;
    static constexpr int fullSurfaceRadius = 6;

    struct VisibilityStats {
        std::size_t residentChunks{};
        std::size_t visibleChunks{};
        std::size_t distanceCulledChunks{};
        std::size_t frustumCulledChunks{};
        std::size_t drawCalls{};
    };

    explicit Renderer(GLFWwindow* window);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void updateMeshes(World& world, const Vec3& cameraPosition, int meshBuildBudget = 4);
    void render(const World& world, const Camera& camera, const WeatherRenderState& weather,
                const CommandConsole& console, int framebufferWidth, int framebufferHeight);

    [[nodiscard]] std::size_t gpuMeshBytes() const { return gpuMeshBytes_; }
    [[nodiscard]] std::size_t meshCount() const { return meshes_.size(); }
    [[nodiscard]] const VisibilityStats& visibilityStats() const { return visibilityStats_; }
    [[nodiscard]] std::uint64_t swapchainRecreationCount() const { return swapchainRecreationCount_; }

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

    struct Buffer {
        VkBuffer handle{};
        VkDeviceMemory memory{};
        void* mapped{};
        VkDeviceSize size{};
    };

    struct DepthTarget {
        VkImage image{};
        VkDeviceMemory memory{};
        VkImageView view{};
    };

    struct GpuMesh {
        ArenaAllocation allocation;
        VkDeviceSize opaqueOffset{};
        VkDeviceSize caveOffset{};
        VkDeviceSize waterOffset{};
        std::uint32_t opaqueVertexCount{};
        std::uint32_t caveVertexCount{};
        std::uint32_t waterVertexCount{};
        MeshDetail detail{MeshDetail::fullSurface};

        [[nodiscard]] std::size_t bytes() const { return allocation.size; }
    };

    struct PendingCopy {
        VkDeviceSize sourceOffset{};
        VkDeviceSize destinationOffset{};
        VkDeviceSize size{};
    };

    struct FrameResources {
        VkCommandBuffer commandBuffer{};
        VkSemaphore imageAvailable{};
        VkFence inFlight{};
        std::vector<ArenaAllocation> retiredAllocations;
    };

    struct TerrainPush {
        Mat4 viewProjection;
        std::array<float, 4> originAndFog{};
        std::array<float, 4> cameraAndTime{};
        std::array<float, 4> weather{};
    };

    struct WeatherPush {
        Mat4 viewProjection;
        std::array<float, 4> configuration{};
    };

    struct UiPush {
        std::array<float, 4> screenAndPointSize{};
        std::array<float, 4> color{};
    };

    void createInstance();
    void cleanup() noexcept;
    void createDebugMessenger();
    void createSurface();
    void pickPhysicalDevice();
    void createDevice();
    void createCommandResources();
    void createPersistentBuffers();
    void createSyncObjects();
    void createSwapchainResources(int framebufferWidth, int framebufferHeight);
    void destroySwapchainResources();
    void recreateSwapchain(int framebufferWidth, int framebufferHeight);
    void createRenderPass();
    void createPipelines();
    void createFramebuffers();

    [[nodiscard]] Buffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                      VkMemoryPropertyFlags properties, bool map);
    void destroyBuffer(Buffer& buffer);
    [[nodiscard]] std::uint32_t findMemoryType(std::uint32_t typeBits,
                                               VkMemoryPropertyFlags properties) const;
    [[nodiscard]] VkShaderModule loadShader(const char* filename) const;
    [[nodiscard]] VkPipeline createPipeline(VkShaderModule vertexShader, VkShaderModule fragmentShader,
                                            VkPrimitiveTopology topology, bool depthTest, bool depthWrite,
                                            bool blend, bool cull, bool terrainVertexInput,
                                            bool weatherVertexInput, VkPipelineLayout layout) const;

    void prepareCurrentFrame();
    void releaseRetiredAllocations(FrameResources& frame);
    [[nodiscard]] bool stageMesh(ChunkCoord coordinate, const ChunkMesh& mesh, MeshDetail detail);
    void erase(ChunkCoord coordinate);
    [[nodiscard]] VkDeviceSize appendEffectData(const void* data, std::size_t bytes,
                                                std::size_t alignment);
    void recordWeather(VkCommandBuffer commandBuffer, const Camera& camera, const Mat4& viewProjection,
                       const WeatherRenderState& weather, float currentTime);
    void recordOverlay(VkCommandBuffer commandBuffer, const CommandConsole& console,
                       int width, int height, double currentTime);

    GLFWwindow* window_{};
    VkInstance instance_{};
    VkDebugUtilsMessengerEXT debugMessenger_{};
    VkSurfaceKHR surface_{};
    VkPhysicalDevice physicalDevice_{};
    VkPhysicalDeviceMemoryProperties memoryProperties_{};
    VkDevice device_{};
    std::uint32_t graphicsQueueFamily_{};
    std::uint32_t presentQueueFamily_{};
    VkQueue graphicsQueue_{};
    VkQueue presentQueue_{};
    VkCommandPool commandPool_{};

    VkSwapchainKHR swapchain_{};
    VkFormat swapchainFormat_{VK_FORMAT_UNDEFINED};
    VkExtent2D swapchainExtent_{};
    std::vector<VkImage> swapchainImages_;
    std::vector<VkImageView> swapchainImageViews_;
    std::vector<DepthTarget> depthTargets_;
    std::vector<VkFramebuffer> framebuffers_;
    std::vector<VkFence> imageFences_;
    std::vector<VkSemaphore> renderFinishedSemaphores_;
    VkFormat depthFormat_{VK_FORMAT_UNDEFINED};
    VkRenderPass renderPass_{};
    VkPipelineLayout terrainPipelineLayout_{};
    VkPipelineLayout weatherPipelineLayout_{};
    VkPipelineLayout uiPipelineLayout_{};
    VkPipeline opaquePipeline_{};
    VkPipeline waterPipeline_{};
    VkPipeline rainPipeline_{};
    VkPipeline snowPipeline_{};
    VkPipeline uiTrianglePipeline_{};
    VkPipeline uiPointPipeline_{};

    Buffer meshBuffer_;
    Buffer stagingBuffer_;
    Buffer effectsBuffer_;
    MeshArenaAllocator meshArena_{gpuMeshBudgetBytes};
    std::array<FrameResources, framesInFlight> frames_{};
    std::uint32_t currentFrame_{};
    bool framePrepared_{};
    VkDeviceSize stagingWriteOffset_{};
    VkDeviceSize effectWriteOffset_{};
    std::vector<PendingCopy> pendingCopies_;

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
    std::uint64_t swapchainRecreationCount_{};
};

static_assert(sizeof(Renderer::VisibilityStats) <= 64);

} // namespace eager
