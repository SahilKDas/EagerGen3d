#include "renderer.hpp"

#include "world.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace eager {
namespace {

constexpr VkDeviceSize stagingSliceBytes = Renderer::stagingRingBytes / Renderer::framesInFlight;
constexpr VkDeviceSize effectsSliceBytes = Renderer::effectsCpuGpuBudgetBytes / Renderer::framesInFlight;
constexpr std::array<const char*, 1> deviceExtensions{VK_KHR_SWAPCHAIN_EXTENSION_NAME};
constexpr std::array<const char*, 1> validationLayers{"VK_LAYER_KHRONOS_validation"};

#ifdef NDEBUG
constexpr bool enableValidation = false;
#else
constexpr bool enableValidation = true;
#endif

void require(VkResult result, std::string_view operation) {
    if (result != VK_SUCCESS) {
        throw std::runtime_error(std::string(operation) + " failed with VkResult " +
                                 std::to_string(static_cast<int>(result)));
    }
}

VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                             VkDebugUtilsMessageTypeFlagsEXT,
                                             const VkDebugUtilsMessengerCallbackDataEXT* data,
                                             void*) {
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        std::cerr << "Vulkan validation: " << data->pMessage << '\n';
    }
    return VK_FALSE;
}

VkDebugUtilsMessengerCreateInfoEXT debugMessengerInfo() {
    VkDebugUtilsMessengerCreateInfoEXT info{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    info.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                           VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    info.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    info.pfnUserCallback = debugCallback;
    return info;
}

bool hasValidationLayer() {
    std::uint32_t count{};
    require(vkEnumerateInstanceLayerProperties(&count, nullptr), "enumerating instance layers");
    std::vector<VkLayerProperties> layers(count);
    require(vkEnumerateInstanceLayerProperties(&count, layers.data()), "enumerating instance layers");
    return std::any_of(layers.begin(), layers.end(), [](const VkLayerProperties& layer) {
        return std::strcmp(layer.layerName, validationLayers.front()) == 0;
    });
}

struct QueueFamilies {
    std::optional<std::uint32_t> graphics;
    std::optional<std::uint32_t> present;

    [[nodiscard]] bool complete() const { return graphics.has_value() && present.has_value(); }
};

QueueFamilies findQueueFamilies(VkPhysicalDevice device, VkSurfaceKHR surface) {
    std::uint32_t count{};
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
    std::vector<VkQueueFamilyProperties> properties(count);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, properties.data());
    QueueFamilies result;
    for (std::uint32_t index = 0; index < count; ++index) {
        if ((properties[index].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0) {
            result.graphics = index;
        }
        VkBool32 presentSupport{};
        require(vkGetPhysicalDeviceSurfaceSupportKHR(device, index, surface, &presentSupport),
                "querying presentation support");
        if (presentSupport == VK_TRUE) {
            result.present = index;
        }
        if (result.complete()) {
            break;
        }
    }
    return result;
}

struct SwapchainSupport {
    VkSurfaceCapabilitiesKHR capabilities{};
    std::vector<VkSurfaceFormatKHR> formats;
    std::vector<VkPresentModeKHR> presentModes;
};

SwapchainSupport querySwapchainSupport(VkPhysicalDevice device, VkSurfaceKHR surface) {
    SwapchainSupport support;
    require(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, surface, &support.capabilities),
            "querying surface capabilities");
    std::uint32_t formatCount{};
    require(vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, nullptr),
            "querying surface formats");
    support.formats.resize(formatCount);
    if (formatCount != 0) {
        require(vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, support.formats.data()),
                "querying surface formats");
    }
    std::uint32_t modeCount{};
    require(vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &modeCount, nullptr),
            "querying present modes");
    support.presentModes.resize(modeCount);
    if (modeCount != 0) {
        require(vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &modeCount,
                                                          support.presentModes.data()),
                "querying present modes");
    }
    return support;
}

bool supportsDeviceExtensions(VkPhysicalDevice device) {
    std::uint32_t count{};
    require(vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr),
            "enumerating device extensions");
    std::vector<VkExtensionProperties> available(count);
    require(vkEnumerateDeviceExtensionProperties(device, nullptr, &count, available.data()),
            "enumerating device extensions");
    for (const char* requiredExtension : deviceExtensions) {
        if (std::none_of(available.begin(), available.end(), [requiredExtension](const auto& extension) {
                return std::strcmp(extension.extensionName, requiredExtension) == 0;
            })) {
            return false;
        }
    }
    return true;
}

std::uint32_t particleHash(std::uint32_t value) {
    value ^= value >> 16U;
    value *= 0x7FEB352DU;
    value ^= value >> 15U;
    value *= 0x846CA68BU;
    return value ^ (value >> 16U);
}

float particleUnit(std::uint32_t index, std::uint32_t salt) {
    return static_cast<float>(particleHash(index ^ salt) & 0x00FFFFFFU) / 16777216.0F;
}

float wrapUnit(float value) { return value - std::floor(value); }

std::size_t alignUp(std::size_t value, std::size_t alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

using Glyph = std::array<std::uint8_t, 7>;

Glyph glyphRows(char character) {
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
    switch (c) {
    case 'A': return {14, 17, 17, 31, 17, 17, 17};
    case 'B': return {30, 17, 17, 30, 17, 17, 30};
    case 'C': return {14, 17, 16, 16, 16, 17, 14};
    case 'D': return {30, 17, 17, 17, 17, 17, 30};
    case 'E': return {31, 16, 16, 30, 16, 16, 31};
    case 'F': return {31, 16, 16, 30, 16, 16, 16};
    case 'G': return {14, 17, 16, 23, 17, 17, 15};
    case 'H': return {17, 17, 17, 31, 17, 17, 17};
    case 'I': return {14, 4, 4, 4, 4, 4, 14};
    case 'J': return {7, 2, 2, 2, 18, 18, 12};
    case 'K': return {17, 18, 20, 24, 20, 18, 17};
    case 'L': return {16, 16, 16, 16, 16, 16, 31};
    case 'M': return {17, 27, 21, 21, 17, 17, 17};
    case 'N': return {17, 25, 21, 19, 17, 17, 17};
    case 'O': return {14, 17, 17, 17, 17, 17, 14};
    case 'P': return {30, 17, 17, 30, 16, 16, 16};
    case 'Q': return {14, 17, 17, 17, 21, 18, 13};
    case 'R': return {30, 17, 17, 30, 20, 18, 17};
    case 'S': return {15, 16, 16, 14, 1, 1, 30};
    case 'T': return {31, 4, 4, 4, 4, 4, 4};
    case 'U': return {17, 17, 17, 17, 17, 17, 14};
    case 'V': return {17, 17, 17, 17, 17, 10, 4};
    case 'W': return {17, 17, 17, 21, 21, 21, 10};
    case 'X': return {17, 17, 10, 4, 10, 17, 17};
    case 'Y': return {17, 17, 10, 4, 4, 4, 4};
    case 'Z': return {31, 1, 2, 4, 8, 16, 31};
    case '0': return {14, 17, 19, 21, 25, 17, 14};
    case '1': return {4, 12, 4, 4, 4, 4, 14};
    case '2': return {14, 17, 1, 2, 4, 8, 31};
    case '3': return {30, 1, 1, 14, 1, 1, 30};
    case '4': return {2, 6, 10, 18, 31, 2, 2};
    case '5': return {31, 16, 16, 30, 1, 1, 30};
    case '6': return {14, 16, 16, 30, 17, 17, 14};
    case '7': return {31, 1, 2, 4, 8, 8, 8};
    case '8': return {14, 17, 17, 14, 17, 17, 14};
    case '9': return {14, 17, 17, 15, 1, 1, 14};
    case '/': return {1, 2, 2, 4, 8, 8, 16};
    case '<': return {2, 4, 8, 16, 8, 4, 2};
    case '>': return {8, 4, 2, 1, 2, 4, 8};
    case ':': return {0, 4, 4, 0, 4, 4, 0};
    case '.': return {0, 0, 0, 0, 0, 12, 12};
    case '-': return {0, 0, 0, 31, 0, 0, 0};
    case '_': return {0, 0, 0, 0, 0, 0, 31};
    case '(': return {2, 4, 8, 8, 8, 4, 2};
    case ')': return {8, 4, 2, 2, 2, 4, 8};
    case '|': return {4, 4, 4, 4, 4, 4, 4};
    case '?': return {14, 17, 1, 2, 4, 0, 4};
    default: return {};
    }
}

} // namespace

static_assert(sizeof(Vertex) == 10);

Renderer::Renderer(GLFWwindow* window) : window_(window) {
    static_assert(sizeof(TerrainPush) == 112);
    static_assert(sizeof(WeatherPush) == 80);
    static_assert(sizeof(UiPush) == 32);
    static_assert(2 * (maximumWeatherVertices * sizeof(WeatherVertex) +
                       WeatherSystem::snowParticleCapacity * sizeof(WeatherVertex) +
                       maximumUiVertices * sizeof(UiVertex)) <= effectsCpuGpuBudgetBytes);
    if (window_ == nullptr) {
        throw std::invalid_argument("Vulkan renderer requires a GLFW window");
    }
    meshes_.reserve(2'500);
    waterDrawOrder_.reserve(2'500);
    meshBuildOrder_.reserve(2'500);
    visibleDrawOrder_.reserve(2'500);
    pendingCopies_.reserve(8);
    weatherVertices_.reserve(maximumWeatherVertices);
    uiVertices_.reserve(maximumUiVertices);
    for (FrameResources& frame : frames_) {
        frame.retiredAllocations.reserve(2'500);
    }

    try {
        createInstance();
        createDebugMessenger();
        createSurface();
        pickPhysicalDevice();
        createDevice();
        createCommandResources();
        createPersistentBuffers();
        createSyncObjects();
        int width{};
        int height{};
        glfwGetFramebufferSize(window_, &width, &height);
        createSwapchainResources(std::max(width, 1), std::max(height, 1));
    } catch (...) {
        cleanup();
        throw;
    }
}

Renderer::~Renderer() { cleanup(); }

void Renderer::cleanup() noexcept {
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
    }
    destroySwapchainResources();
    destroyBuffer(effectsBuffer_);
    destroyBuffer(stagingBuffer_);
    destroyBuffer(meshBuffer_);
    if (device_ != VK_NULL_HANDLE) {
        for (FrameResources& frame : frames_) {
            if (frame.imageAvailable != VK_NULL_HANDLE) vkDestroySemaphore(device_, frame.imageAvailable, nullptr);
            if (frame.inFlight != VK_NULL_HANDLE) vkDestroyFence(device_, frame.inFlight, nullptr);
        }
        if (commandPool_ != VK_NULL_HANDLE) vkDestroyCommandPool(device_, commandPool_, nullptr);
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE;
    }
    if (surface_ != VK_NULL_HANDLE && instance_ != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
        surface_ = VK_NULL_HANDLE;
    }
    if (debugMessenger_ != VK_NULL_HANDLE) {
        const auto destroy = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT"));
        if (destroy != nullptr) destroy(instance_, debugMessenger_, nullptr);
        debugMessenger_ = VK_NULL_HANDLE;
    }
    if (instance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
    }
}

void Renderer::createInstance() {
    if (enableValidation && !hasValidationLayer()) {
        throw std::runtime_error("VK_LAYER_KHRONOS_validation is required by debug builds");
    }
    VkApplicationInfo application{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    application.pApplicationName = "EagerGen3D";
    application.applicationVersion = VK_MAKE_API_VERSION(0, 0, 2, 0);
    application.pEngineName = "Eager Vulkan Core";
    application.engineVersion = VK_MAKE_API_VERSION(0, 0, 2, 0);
    application.apiVersion = VK_API_VERSION_1_3;

    std::uint32_t glfwExtensionCount{};
    const char** glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);
    if (glfwExtensions == nullptr || glfwExtensionCount == 0) {
        throw std::runtime_error("GLFW returned no Vulkan instance extensions");
    }
    std::vector<const char*> extensions(glfwExtensions, glfwExtensions + glfwExtensionCount);
    if (enableValidation) extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);

    VkDebugUtilsMessengerCreateInfoEXT debugInfo = debugMessengerInfo();
    VkInstanceCreateInfo createInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    createInfo.pApplicationInfo = &application;
    createInfo.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
    createInfo.ppEnabledExtensionNames = extensions.data();
    if (enableValidation) {
        createInfo.enabledLayerCount = static_cast<std::uint32_t>(validationLayers.size());
        createInfo.ppEnabledLayerNames = validationLayers.data();
        createInfo.pNext = &debugInfo;
    }
    require(vkCreateInstance(&createInfo, nullptr, &instance_), "creating Vulkan 1.3 instance");
}

void Renderer::createDebugMessenger() {
    if (!enableValidation) return;
    const auto create = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(instance_, "vkCreateDebugUtilsMessengerEXT"));
    if (create == nullptr) throw std::runtime_error("VK_EXT_debug_utils entry point is unavailable");
    VkDebugUtilsMessengerCreateInfoEXT info = debugMessengerInfo();
    require(create(instance_, &info, nullptr, &debugMessenger_), "creating Vulkan debug messenger");
}

void Renderer::createSurface() {
    require(glfwCreateWindowSurface(instance_, window_, nullptr, &surface_), "creating GLFW Vulkan surface");
}

void Renderer::pickPhysicalDevice() {
    std::uint32_t count{};
    require(vkEnumeratePhysicalDevices(instance_, &count, nullptr), "enumerating Vulkan devices");
    if (count == 0) throw std::runtime_error("no Vulkan physical devices found");
    std::vector<VkPhysicalDevice> devices(count);
    require(vkEnumeratePhysicalDevices(instance_, &count, devices.data()), "enumerating Vulkan devices");

    int bestScore = -1;
    for (VkPhysicalDevice candidate : devices) {
        VkPhysicalDeviceProperties properties{};
        VkPhysicalDeviceVulkan13Features features13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        features.pNext = &features13;
        vkGetPhysicalDeviceProperties(candidate, &properties);
        vkGetPhysicalDeviceFeatures2(candidate, &features);
        if (properties.apiVersion < VK_API_VERSION_1_3 || features.features.largePoints != VK_TRUE ||
            features13.shaderDemoteToHelperInvocation != VK_TRUE ||
            !findQueueFamilies(candidate, surface_).complete() || !supportsDeviceExtensions(candidate)) {
            continue;
        }
        const SwapchainSupport support = querySwapchainSupport(candidate, surface_);
        if (support.formats.empty() || support.presentModes.empty()) continue;
        VkFormatProperties normalFormat{};
        vkGetPhysicalDeviceFormatProperties(candidate, VK_FORMAT_R8G8B8_SINT, &normalFormat);
        VkFormatProperties positionFormat{};
        vkGetPhysicalDeviceFormatProperties(candidate, VK_FORMAT_R16G16_UINT, &positionFormat);
        if ((normalFormat.bufferFeatures & VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT) == 0 ||
            (positionFormat.bufferFeatures & VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT) == 0) continue;
        const int score = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 10'000 :
                          properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 5'000 : 1'000;
        if (score > bestScore) {
            bestScore = score;
            physicalDevice_ = candidate;
        }
    }
    if (physicalDevice_ == VK_NULL_HANDLE) {
        throw std::runtime_error("no Vulkan 1.3 device supports swapchain, large points, and packed normals");
    }
    const QueueFamilies families = findQueueFamilies(physicalDevice_, surface_);
    graphicsQueueFamily_ = *families.graphics;
    presentQueueFamily_ = *families.present;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memoryProperties_);
}

void Renderer::createDevice() {
    const float priority = 1.0F;
    const std::set<std::uint32_t> uniqueFamilies{graphicsQueueFamily_, presentQueueFamily_};
    std::vector<VkDeviceQueueCreateInfo> queues;
    for (const std::uint32_t family : uniqueFamilies) {
        VkDeviceQueueCreateInfo queue{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queue.queueFamilyIndex = family;
        queue.queueCount = 1;
        queue.pQueuePriorities = &priority;
        queues.push_back(queue);
    }
    VkPhysicalDeviceFeatures features{};
    features.largePoints = VK_TRUE;
    VkPhysicalDeviceVulkan13Features features13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    features13.shaderDemoteToHelperInvocation = VK_TRUE;
    VkDeviceCreateInfo createInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    createInfo.pNext = &features13;
    createInfo.queueCreateInfoCount = static_cast<std::uint32_t>(queues.size());
    createInfo.pQueueCreateInfos = queues.data();
    createInfo.enabledExtensionCount = static_cast<std::uint32_t>(deviceExtensions.size());
    createInfo.ppEnabledExtensionNames = deviceExtensions.data();
    createInfo.pEnabledFeatures = &features;
    require(vkCreateDevice(physicalDevice_, &createInfo, nullptr, &device_), "creating Vulkan device");
    vkGetDeviceQueue(device_, graphicsQueueFamily_, 0, &graphicsQueue_);
    vkGetDeviceQueue(device_, presentQueueFamily_, 0, &presentQueue_);
}

void Renderer::createCommandResources() {
    VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool.queueFamilyIndex = graphicsQueueFamily_;
    require(vkCreateCommandPool(device_, &pool, nullptr, &commandPool_), "creating Vulkan command pool");
    std::array<VkCommandBuffer, framesInFlight> commands{};
    VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    allocate.commandPool = commandPool_;
    allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocate.commandBufferCount = framesInFlight;
    require(vkAllocateCommandBuffers(device_, &allocate, commands.data()), "allocating Vulkan command buffers");
    for (std::uint32_t index = 0; index < framesInFlight; ++index) {
        frames_[index].commandBuffer = commands[index];
    }
}

Renderer::Buffer Renderer::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                        VkMemoryPropertyFlags properties, bool map) {
    Buffer buffer;
    buffer.size = size;
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = size;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    require(vkCreateBuffer(device_, &info, nullptr, &buffer.handle), "creating Vulkan buffer");
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device_, buffer.handle, &requirements);
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = findMemoryType(requirements.memoryTypeBits, properties);
    require(vkAllocateMemory(device_, &allocation, nullptr, &buffer.memory), "allocating Vulkan buffer memory");
    require(vkBindBufferMemory(device_, buffer.handle, buffer.memory, 0), "binding Vulkan buffer memory");
    if (map) {
        require(vkMapMemory(device_, buffer.memory, 0, size, 0, &buffer.mapped), "mapping Vulkan buffer memory");
    }
    return buffer;
}

void Renderer::destroyBuffer(Buffer& buffer) {
    if (device_ == VK_NULL_HANDLE) return;
    if (buffer.mapped != nullptr) vkUnmapMemory(device_, buffer.memory);
    if (buffer.handle != VK_NULL_HANDLE) vkDestroyBuffer(device_, buffer.handle, nullptr);
    if (buffer.memory != VK_NULL_HANDLE) vkFreeMemory(device_, buffer.memory, nullptr);
    buffer = {};
}

std::uint32_t Renderer::findMemoryType(std::uint32_t typeBits, VkMemoryPropertyFlags properties) const {
    for (std::uint32_t index = 0; index < memoryProperties_.memoryTypeCount; ++index) {
        if ((typeBits & (1U << index)) != 0 &&
            (memoryProperties_.memoryTypes[index].propertyFlags & properties) == properties) {
            return index;
        }
    }
    throw std::runtime_error("no compatible Vulkan memory type found");
}

void Renderer::createPersistentBuffers() {
    meshBuffer_ = createBuffer(gpuMeshBudgetBytes,
                               VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                               VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    stagingBuffer_ = createBuffer(stagingRingBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    effectsBuffer_ = createBuffer(effectsCpuGpuBudgetBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
}

void Renderer::createSyncObjects() {
    VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (FrameResources& frame : frames_) {
        require(vkCreateSemaphore(device_, &semaphore, nullptr, &frame.imageAvailable),
                "creating image-available semaphore");
        require(vkCreateFence(device_, &fence, nullptr, &frame.inFlight), "creating frame fence");
    }
}

void Renderer::createSwapchainResources(int framebufferWidth, int framebufferHeight) {
    const SwapchainSupport support = querySwapchainSupport(physicalDevice_, surface_);
    auto format = support.formats.front();
    for (const VkSurfaceFormatKHR candidate : support.formats) {
        if (candidate.format == VK_FORMAT_B8G8R8A8_SRGB &&
            candidate.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            format = candidate;
            break;
        }
    }
    VkExtent2D extent{};
    if (support.capabilities.currentExtent.width != std::numeric_limits<std::uint32_t>::max()) {
        extent = support.capabilities.currentExtent;
    } else {
        extent.width = std::clamp(static_cast<std::uint32_t>(framebufferWidth),
                                  support.capabilities.minImageExtent.width,
                                  support.capabilities.maxImageExtent.width);
        extent.height = std::clamp(static_cast<std::uint32_t>(framebufferHeight),
                                   support.capabilities.minImageExtent.height,
                                   support.capabilities.maxImageExtent.height);
    }
    std::uint32_t imageCount = support.capabilities.minImageCount + 1;
    if (support.capabilities.maxImageCount != 0) imageCount = std::min(imageCount, support.capabilities.maxImageCount);
    imageCount = std::max(support.capabilities.minImageCount, std::min(imageCount, 3U));

    VkSwapchainCreateInfoKHR createInfo{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    createInfo.surface = surface_;
    createInfo.minImageCount = imageCount;
    createInfo.imageFormat = format.format;
    createInfo.imageColorSpace = format.colorSpace;
    createInfo.imageExtent = extent;
    createInfo.imageArrayLayers = 1;
    createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    const std::array<std::uint32_t, 2> families{graphicsQueueFamily_, presentQueueFamily_};
    if (graphicsQueueFamily_ != presentQueueFamily_) {
        createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        createInfo.queueFamilyIndexCount = static_cast<std::uint32_t>(families.size());
        createInfo.pQueueFamilyIndices = families.data();
    } else {
        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }
    createInfo.preTransform = support.capabilities.currentTransform;
    createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    createInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    createInfo.clipped = VK_TRUE;
    require(vkCreateSwapchainKHR(device_, &createInfo, nullptr, &swapchain_), "creating Vulkan swapchain");

    swapchainFormat_ = format.format;
    swapchainExtent_ = extent;
    require(vkGetSwapchainImagesKHR(device_, swapchain_, &imageCount, nullptr), "querying swapchain images");
    swapchainImages_.resize(imageCount);
    require(vkGetSwapchainImagesKHR(device_, swapchain_, &imageCount, swapchainImages_.data()),
            "querying swapchain images");
    renderFinishedSemaphores_.resize(imageCount);
    VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (VkSemaphore& renderFinished : renderFinishedSemaphores_) {
        require(vkCreateSemaphore(device_, &semaphore, nullptr, &renderFinished),
                "creating per-image render-finished semaphore");
    }
    swapchainImageViews_.resize(imageCount);
    for (std::size_t index = 0; index < swapchainImages_.size(); ++index) {
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = swapchainImages_[index];
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = swapchainFormat_;
        view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        view.subresourceRange.levelCount = 1;
        view.subresourceRange.layerCount = 1;
        require(vkCreateImageView(device_, &view, nullptr, &swapchainImageViews_[index]),
                "creating swapchain image view");
    }

    constexpr std::array<VkFormat, 3> depthCandidates{
        VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT};
    for (const VkFormat candidate : depthCandidates) {
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(physicalDevice_, candidate, &properties);
        if ((properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0) {
            depthFormat_ = candidate;
            break;
        }
    }
    if (depthFormat_ == VK_FORMAT_UNDEFINED) throw std::runtime_error("no Vulkan depth format available");
    createRenderPass();
    createPipelines();

    depthTargets_.resize(imageCount);
    for (DepthTarget& target : depthTargets_) {
        VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        image.imageType = VK_IMAGE_TYPE_2D;
        image.extent = {swapchainExtent_.width, swapchainExtent_.height, 1};
        image.mipLevels = 1;
        image.arrayLayers = 1;
        image.format = depthFormat_;
        image.tiling = VK_IMAGE_TILING_OPTIMAL;
        image.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        image.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        image.samples = VK_SAMPLE_COUNT_1_BIT;
        image.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        require(vkCreateImage(device_, &image, nullptr, &target.image), "creating depth image");
        VkMemoryRequirements requirements{};
        vkGetImageMemoryRequirements(device_, target.image, &requirements);
        VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        allocation.allocationSize = requirements.size;
        allocation.memoryTypeIndex = findMemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        require(vkAllocateMemory(device_, &allocation, nullptr, &target.memory), "allocating depth memory");
        require(vkBindImageMemory(device_, target.image, target.memory, 0), "binding depth memory");
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = target.image;
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = depthFormat_;
        view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        view.subresourceRange.levelCount = 1;
        view.subresourceRange.layerCount = 1;
        require(vkCreateImageView(device_, &view, nullptr, &target.view), "creating depth image view");
    }
    createFramebuffers();
    imageFences_.assign(imageCount, VK_NULL_HANDLE);
}

void Renderer::createRenderPass() {
    VkAttachmentDescription color{};
    color.format = swapchainFormat_;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    VkAttachmentDescription depth{};
    depth.format = depthFormat_;
    depth.samples = VK_SAMPLE_COUNT_1_BIT;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depth.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depth.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depth.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depth.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    const std::array<VkAttachmentDescription, 2> attachments{color, depth};
    VkAttachmentReference colorReference{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference depthReference{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorReference;
    subpass.pDepthStencilAttachment = &depthReference;
    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                              VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.dstStageMask = dependency.srcStageMask;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                               VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.attachmentCount = static_cast<std::uint32_t>(attachments.size());
    info.pAttachments = attachments.data();
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = 1;
    info.pDependencies = &dependency;
    require(vkCreateRenderPass(device_, &info, nullptr, &renderPass_), "creating Vulkan render pass");
}

VkShaderModule Renderer::loadShader(const char* filename) const {
    const std::filesystem::path path = std::filesystem::path(EAGERGEN3D_SHADER_DIR) / filename;
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) throw std::runtime_error("cannot open SPIR-V shader: " + path.string());
    const std::streamsize size = input.tellg();
    if (size <= 0 || size % 4 != 0) throw std::runtime_error("invalid SPIR-V shader: " + path.string());
    std::vector<std::uint32_t> code(static_cast<std::size_t>(size) / sizeof(std::uint32_t));
    input.seekg(0);
    input.read(reinterpret_cast<char*>(code.data()), size);
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = static_cast<std::size_t>(size);
    info.pCode = code.data();
    VkShaderModule shader{};
    require(vkCreateShaderModule(device_, &info, nullptr, &shader), "creating shader module");
    return shader;
}

VkPipeline Renderer::createPipeline(VkShaderModule vertexShader, VkShaderModule fragmentShader,
                                    VkPrimitiveTopology topology, bool depthTest, bool depthWrite,
                                    bool blend, bool cull, bool terrainVertexInput,
                                    bool weatherVertexInput, VkPipelineLayout layout) const {
    const std::array<VkPipelineShaderStageCreateInfo, 2> stages{{
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT,
         vertexShader, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT,
         fragmentShader, "main", nullptr},
    }};
    VkVertexInputBindingDescription binding{};
    std::array<VkVertexInputAttributeDescription, 4> attributes{};
    std::uint32_t attributeCount{};
    if (terrainVertexInput) {
        binding = {0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        attributes[0] = {0, 0, VK_FORMAT_R16G16_UINT, 0};
        attributes[1] = {1, 0, VK_FORMAT_R16_UINT, 4};
        attributes[2] = {2, 0, VK_FORMAT_R8_UINT, 6};
        attributes[3] = {3, 0, VK_FORMAT_R8G8B8_SINT, 7};
        attributeCount = 4;
    } else if (weatherVertexInput) {
        binding = {0, sizeof(WeatherVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        attributes[0] = {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0};
        attributeCount = 1;
    } else {
        binding = {0, sizeof(UiVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        attributes[0] = {0, 0, VK_FORMAT_R32G32_SFLOAT, 0};
        attributeCount = 1;
    }
    VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &binding;
    vertexInput.vertexAttributeDescriptionCount = attributeCount;
    vertexInput.pVertexAttributeDescriptions = attributes.data();
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = topology;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = cull ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0F;
    VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = depthTest;
    depth.depthWriteEnable = depthWrite;
    depth.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineColorBlendAttachmentState blendAttachment{};
    blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                     VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    blendAttachment.blendEnable = blend;
    blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
    VkPipelineColorBlendStateCreateInfo colorBlend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    colorBlend.attachmentCount = 1;
    colorBlend.pAttachments = &blendAttachment;
    constexpr std::array<VkDynamicState, 2> dynamicStates{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = static_cast<std::uint32_t>(dynamicStates.size());
    dynamic.pDynamicStates = dynamicStates.data();
    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.stageCount = static_cast<std::uint32_t>(stages.size());
    info.pStages = stages.data();
    info.pVertexInputState = &vertexInput;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &multisample;
    info.pDepthStencilState = &depth;
    info.pColorBlendState = &colorBlend;
    info.pDynamicState = &dynamic;
    info.layout = layout;
    info.renderPass = renderPass_;
    VkPipeline pipeline{};
    require(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline),
            "creating Vulkan graphics pipeline");
    return pipeline;
}

void Renderer::createPipelines() {
    auto createLayout = [&](std::uint32_t size, VkPipelineLayout& layout) {
        VkPushConstantRange range{};
        range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        range.size = size;
        VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        info.pushConstantRangeCount = 1;
        info.pPushConstantRanges = &range;
        require(vkCreatePipelineLayout(device_, &info, nullptr, &layout), "creating pipeline layout");
    };
    createLayout(sizeof(TerrainPush), terrainPipelineLayout_);
    createLayout(sizeof(WeatherPush), weatherPipelineLayout_);
    createLayout(sizeof(UiPush), uiPipelineLayout_);

    const VkShaderModule terrainVertex = loadShader("terrain.vert.spv");
    const VkShaderModule terrainFragment = loadShader("terrain.frag.spv");
    const VkShaderModule weatherVertex = loadShader("weather.vert.spv");
    const VkShaderModule weatherFragment = loadShader("weather.frag.spv");
    const VkShaderModule uiVertex = loadShader("ui.vert.spv");
    const VkShaderModule uiFragment = loadShader("ui.frag.spv");
    try {
        opaquePipeline_ = createPipeline(terrainVertex, terrainFragment, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
                                         true, true, false, true, true, false, terrainPipelineLayout_);
        waterPipeline_ = createPipeline(terrainVertex, terrainFragment, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
                                        true, false, true, false, true, false, terrainPipelineLayout_);
        rainPipeline_ = createPipeline(weatherVertex, weatherFragment, VK_PRIMITIVE_TOPOLOGY_LINE_LIST,
                                       true, false, true, false, false, true, weatherPipelineLayout_);
        snowPipeline_ = createPipeline(weatherVertex, weatherFragment, VK_PRIMITIVE_TOPOLOGY_POINT_LIST,
                                       true, false, true, false, false, true, weatherPipelineLayout_);
        uiTrianglePipeline_ = createPipeline(uiVertex, uiFragment, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
                                             false, false, true, false, false, false, uiPipelineLayout_);
        uiPointPipeline_ = createPipeline(uiVertex, uiFragment, VK_PRIMITIVE_TOPOLOGY_POINT_LIST,
                                          false, false, true, false, false, false, uiPipelineLayout_);
    } catch (...) {
        vkDestroyShaderModule(device_, terrainVertex, nullptr);
        vkDestroyShaderModule(device_, terrainFragment, nullptr);
        vkDestroyShaderModule(device_, weatherVertex, nullptr);
        vkDestroyShaderModule(device_, weatherFragment, nullptr);
        vkDestroyShaderModule(device_, uiVertex, nullptr);
        vkDestroyShaderModule(device_, uiFragment, nullptr);
        throw;
    }
    vkDestroyShaderModule(device_, terrainVertex, nullptr);
    vkDestroyShaderModule(device_, terrainFragment, nullptr);
    vkDestroyShaderModule(device_, weatherVertex, nullptr);
    vkDestroyShaderModule(device_, weatherFragment, nullptr);
    vkDestroyShaderModule(device_, uiVertex, nullptr);
    vkDestroyShaderModule(device_, uiFragment, nullptr);
}

void Renderer::createFramebuffers() {
    framebuffers_.resize(swapchainImages_.size());
    for (std::size_t index = 0; index < framebuffers_.size(); ++index) {
        const std::array<VkImageView, 2> attachments{swapchainImageViews_[index], depthTargets_[index].view};
        VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        info.renderPass = renderPass_;
        info.attachmentCount = static_cast<std::uint32_t>(attachments.size());
        info.pAttachments = attachments.data();
        info.width = swapchainExtent_.width;
        info.height = swapchainExtent_.height;
        info.layers = 1;
        require(vkCreateFramebuffer(device_, &info, nullptr, &framebuffers_[index]),
                "creating Vulkan framebuffer");
    }
}

void Renderer::destroySwapchainResources() {
    if (device_ == VK_NULL_HANDLE) return;
    for (VkFramebuffer framebuffer : framebuffers_) vkDestroyFramebuffer(device_, framebuffer, nullptr);
    framebuffers_.clear();
    for (DepthTarget& target : depthTargets_) {
        if (target.view != VK_NULL_HANDLE) vkDestroyImageView(device_, target.view, nullptr);
        if (target.image != VK_NULL_HANDLE) vkDestroyImage(device_, target.image, nullptr);
        if (target.memory != VK_NULL_HANDLE) vkFreeMemory(device_, target.memory, nullptr);
    }
    depthTargets_.clear();
    for (VkPipeline pipeline : {opaquePipeline_, waterPipeline_, rainPipeline_, snowPipeline_,
                                uiTrianglePipeline_, uiPointPipeline_}) {
        if (pipeline != VK_NULL_HANDLE) vkDestroyPipeline(device_, pipeline, nullptr);
    }
    opaquePipeline_ = waterPipeline_ = rainPipeline_ = snowPipeline_ = VK_NULL_HANDLE;
    uiTrianglePipeline_ = uiPointPipeline_ = VK_NULL_HANDLE;
    for (VkPipelineLayout layout : {terrainPipelineLayout_, weatherPipelineLayout_, uiPipelineLayout_}) {
        if (layout != VK_NULL_HANDLE) vkDestroyPipelineLayout(device_, layout, nullptr);
    }
    terrainPipelineLayout_ = weatherPipelineLayout_ = uiPipelineLayout_ = VK_NULL_HANDLE;
    if (renderPass_ != VK_NULL_HANDLE) vkDestroyRenderPass(device_, renderPass_, nullptr);
    renderPass_ = VK_NULL_HANDLE;
    for (VkImageView view : swapchainImageViews_) vkDestroyImageView(device_, view, nullptr);
    swapchainImageViews_.clear();
    swapchainImages_.clear();
    imageFences_.clear();
    for (VkSemaphore semaphore : renderFinishedSemaphores_) {
        vkDestroySemaphore(device_, semaphore, nullptr);
    }
    renderFinishedSemaphores_.clear();
    if (swapchain_ != VK_NULL_HANDLE) vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    swapchain_ = VK_NULL_HANDLE;
}

void Renderer::releaseRetiredAllocations(FrameResources& frame) {
    for (const ArenaAllocation allocation : frame.retiredAllocations) meshArena_.release(allocation);
    frame.retiredAllocations.clear();
}

void Renderer::recreateSwapchain(int framebufferWidth, int framebufferHeight) {
    ++swapchainRecreationCount_;
    require(vkDeviceWaitIdle(device_), "waiting for swapchain recreation");
    for (FrameResources& frame : frames_) releaseRetiredAllocations(frame);
    destroySwapchainResources();
    createSwapchainResources(framebufferWidth, framebufferHeight);
}

void Renderer::prepareCurrentFrame() {
    if (framePrepared_) return;
    FrameResources& frame = frames_[currentFrame_];
    require(vkWaitForFences(device_, 1, &frame.inFlight, VK_TRUE, UINT64_MAX), "waiting for frame fence");
    releaseRetiredAllocations(frame);
    pendingCopies_.clear();
    stagingWriteOffset_ = static_cast<VkDeviceSize>(currentFrame_) * stagingSliceBytes;
    effectWriteOffset_ = static_cast<VkDeviceSize>(currentFrame_) * effectsSliceBytes;
    framePrepared_ = true;
}

void Renderer::erase(ChunkCoord coordinate) {
    const auto iterator = meshes_.find(coordinate);
    if (iterator == meshes_.end()) return;
    frames_[currentFrame_].retiredAllocations.push_back(iterator->second.allocation);
    gpuMeshBytes_ -= iterator->second.bytes();
    meshes_.erase(iterator);
}

bool Renderer::stageMesh(ChunkCoord coordinate, const ChunkMesh& mesh, MeshDetail detail) {
    const std::size_t opaqueBytes = mesh.opaqueVertices.size() * sizeof(Vertex);
    const std::size_t caveBytes = mesh.caveVertices.size() * sizeof(Vertex);
    const std::size_t waterBytes = mesh.waterVertices.size() * sizeof(Vertex);
    const std::size_t caveRelativeOffset = alignUp(opaqueBytes, 4);
    const std::size_t waterRelativeOffset = alignUp(caveRelativeOffset + caveBytes, 4);
    const std::size_t totalBytes = waterRelativeOffset + waterBytes;
    if (totalBytes == 0) {
        erase(coordinate);
        return true;
    }
    const VkDeviceSize sliceEnd = (static_cast<VkDeviceSize>(currentFrame_) + 1) * stagingSliceBytes;
    if (stagingWriteOffset_ + totalBytes > sliceEnd) return false;
    const auto allocation = meshArena_.allocate(totalBytes, 4);
    if (!allocation) return false;

    auto* destination = static_cast<std::byte*>(stagingBuffer_.mapped) + stagingWriteOffset_;
    if (opaqueBytes != 0) std::memcpy(destination, mesh.opaqueVertices.data(), opaqueBytes);
    if (caveBytes != 0) std::memcpy(destination + caveRelativeOffset, mesh.caveVertices.data(), caveBytes);
    if (waterBytes != 0) std::memcpy(destination + waterRelativeOffset, mesh.waterVertices.data(), waterBytes);
    erase(coordinate);
    const GpuMesh gpuMesh{
        .allocation = *allocation,
        .opaqueOffset = static_cast<VkDeviceSize>(allocation->offset),
        .caveOffset = static_cast<VkDeviceSize>(allocation->offset + caveRelativeOffset),
        .waterOffset = static_cast<VkDeviceSize>(allocation->offset + waterRelativeOffset),
        .opaqueVertexCount = static_cast<std::uint32_t>(mesh.opaqueVertices.size()),
        .caveVertexCount = static_cast<std::uint32_t>(mesh.caveVertices.size()),
        .waterVertexCount = static_cast<std::uint32_t>(mesh.waterVertices.size()),
        .detail = detail,
    };
    pendingCopies_.push_back({stagingWriteOffset_, static_cast<VkDeviceSize>(allocation->offset), totalBytes});
    stagingWriteOffset_ += totalBytes;
    gpuMeshBytes_ += totalBytes;
    meshes_.emplace(coordinate, gpuMesh);
    return true;
}

void Renderer::updateMeshes(World& world, const Vec3& cameraPosition, int meshBuildBudget) {
    prepareCurrentFrame();
    const ChunkCoord cameraChunk{
        floorDivide(static_cast<int>(std::floor(cameraPosition.x)), chunkSizeX),
        floorDivide(static_cast<int>(std::floor(cameraPosition.z)), chunkSizeZ),
    };
    auto desiredDetail = [cameraChunk](ChunkCoord coordinate) {
        const int distance = std::max(std::abs(coordinate.x - cameraChunk.x),
                                      std::abs(coordinate.z - cameraChunk.z));
        return distance <= fullSurfaceRadius ? MeshDetail::fullSurface : MeshDetail::distantHeightfield;
    };
    for (auto iterator = meshes_.begin(); iterator != meshes_.end();) {
        if (!world.chunks().contains(iterator->first)) {
            const ChunkCoord coordinate = iterator->first;
            ++iterator;
            erase(coordinate);
        } else {
            ++iterator;
        }
    }
    for (auto& [coordinate, chunk] : world.chunks()) {
        const auto mesh = meshes_.find(coordinate);
        if (mesh != meshes_.end()) {
            const MeshDetail detail = desiredDetail(coordinate);
            if (mesh->second.detail != detail) {
                chunk->meshDirty = true;
            } else if (detail == MeshDetail::distantHeightfield) {
                // Distant geometry queries deterministic surface heights and only this
                // chunk's water. Neighbor arrival cannot change it, so discard the
                // conservative voxel-neighbor dirty flag instead of rebuilding it.
                chunk->meshDirty = false;
            }
        }
    }
    if (meshBuildBudget <= 0) return;
    meshBuildOrder_.clear();
    for (const auto& [coordinate, chunk] : world.chunks()) {
        if (chunk->meshDirty) meshBuildOrder_.push_back(coordinate);
    }
    std::sort(meshBuildOrder_.begin(), meshBuildOrder_.end(), [cameraPosition](ChunkCoord a, ChunkCoord b) {
        const float ax = static_cast<float>(a.x * chunkSizeX + chunkSizeX / 2) - cameraPosition.x;
        const float az = static_cast<float>(a.z * chunkSizeZ + chunkSizeZ / 2) - cameraPosition.z;
        const float bx = static_cast<float>(b.x * chunkSizeX + chunkSizeX / 2) - cameraPosition.x;
        const float bz = static_cast<float>(b.z * chunkSizeZ + chunkSizeZ / 2) - cameraPosition.z;
        return ax * ax + az * az < bx * bx + bz * bz;
    });

    int built{};
    for (const ChunkCoord coordinate : meshBuildOrder_) {
        if (built >= meshBuildBudget) break;
        Chunk* chunk = world.findChunk(coordinate);
        if (chunk == nullptr || !chunk->meshDirty) continue;
        const MeshDetail detail = desiredDetail(coordinate);
        mesher_.buildInto(*chunk, world, scratchMesh_, detail);
        const auto old = meshes_.find(coordinate);
        const std::size_t oldBytes = old == meshes_.end() ? 0 : old->second.bytes();
        if (gpuMeshBytes_ - oldBytes + scratchMesh_.bytes() > gpuMeshBudgetBytes) continue;
        const VkDeviceSize sliceEnd = (static_cast<VkDeviceSize>(currentFrame_) + 1) * stagingSliceBytes;
        if (stagingWriteOffset_ + scratchMesh_.bytes() > sliceEnd) break;
        if (scratchMesh_.capacityExceeded) {
            std::cerr << "warning: mesh vertex cap reached for chunk " << coordinate.x << ',' << coordinate.z << '\n';
        }
        if (!stageMesh(coordinate, scratchMesh_, detail)) continue;
        chunk->meshDirty = false;
        ++built;
    }
}

VkDeviceSize Renderer::appendEffectData(const void* data, std::size_t bytes, std::size_t alignment) {
    effectWriteOffset_ = alignUp(static_cast<std::size_t>(effectWriteOffset_), alignment);
    const VkDeviceSize sliceEnd = (static_cast<VkDeviceSize>(currentFrame_) + 1) * effectsSliceBytes;
    if (effectWriteOffset_ + bytes > sliceEnd) {
        throw std::runtime_error("fixed Vulkan effects buffer capacity exceeded");
    }
    const VkDeviceSize offset = effectWriteOffset_;
    std::memcpy(static_cast<std::byte*>(effectsBuffer_.mapped) + offset, data, bytes);
    effectWriteOffset_ += bytes;
    return offset;
}

void Renderer::recordWeather(VkCommandBuffer commandBuffer, const Camera& camera,
                             const Mat4& viewProjection, const WeatherRenderState& weather,
                             float currentTime) {
    auto draw = [&](VkPipeline pipeline, float pointSize, float kind) {
        if (weatherVertices_.empty()) return;
        const VkDeviceSize offset = appendEffectData(weatherVertices_.data(),
                                                     weatherVertices_.size() * sizeof(WeatherVertex),
                                                     alignof(WeatherVertex));
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdBindVertexBuffers(commandBuffer, 0, 1, &effectsBuffer_.handle, &offset);
        const WeatherPush push{viewProjection, {pointSize, kind, 0.0F, 0.0F}};
        vkCmdPushConstants(commandBuffer, weatherPipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(push), &push);
        vkCmdDraw(commandBuffer, static_cast<std::uint32_t>(weatherVertices_.size()), 1, 0, 0);
        ++visibilityStats_.drawCalls;
    };

    if (weather.rainIntensity > 0.001F) {
        const float rainCapacity = static_cast<float>(WeatherSystem::rainParticleCapacity);
        const float stormCapacity = static_cast<float>(WeatherSystem::stormParticleCapacity);
        const std::size_t maximumDrops = static_cast<std::size_t>(
            rainCapacity + (stormCapacity - rainCapacity) * weather.stormIntensity);
        const std::size_t dropCount = static_cast<std::size_t>(maximumDrops * weather.rainIntensity);
        weatherVertices_.clear();
        for (std::size_t index = 0; index < dropCount; ++index) {
            const auto particle = static_cast<std::uint32_t>(index);
            const float phase = wrapUnit(particleUnit(particle, 0x81A2U) + currentTime *
                                         (0.48F + weather.stormIntensity * 0.34F));
            const float windOffset = currentTime * weather.windIntensity * 1.8F;
            const float x = camera.position().x + (particleUnit(particle, 0xA17DU) - 0.5F) * 82.0F +
                            std::fmod(windOffset, 7.0F);
            const float z = camera.position().z + (particleUnit(particle, 0xC31FU) - 0.5F) * 82.0F +
                            std::fmod(windOffset * 0.37F, 5.0F);
            const float y = camera.position().y + 35.0F - phase * 58.0F;
            const float alpha = (0.30F + particleUnit(particle, 0x11FAU) * 0.38F) * weather.rainIntensity;
            const float slant = 0.35F + weather.windIntensity * 1.25F;
            const float length = 1.8F + weather.stormIntensity * 1.5F;
            weatherVertices_.push_back({x, y, z, alpha});
            weatherVertices_.push_back({x - slant, y - length, z - slant * 0.22F, alpha});
        }
        draw(rainPipeline_, 1.0F, 0.0F);
    }
    if (weather.snowIntensity > 0.001F) {
        const std::size_t flakeCount = static_cast<std::size_t>(WeatherSystem::snowParticleCapacity *
                                                                weather.snowIntensity);
        weatherVertices_.clear();
        for (std::size_t index = 0; index < flakeCount; ++index) {
            const auto particle = static_cast<std::uint32_t>(index);
            const float phase = wrapUnit(particleUnit(particle, 0x5A01U) + currentTime * 0.075F);
            const float sway = std::sin(currentTime * 0.75F + particleUnit(particle, 0x90E1U) * 12.0F);
            const float x = camera.position().x + (particleUnit(particle, 0x2341U) - 0.5F) * 72.0F +
                            sway * (0.8F + weather.windIntensity);
            const float z = camera.position().z + (particleUnit(particle, 0x7712U) - 0.5F) * 72.0F +
                            std::cos(currentTime * 0.54F + static_cast<float>(index)) * 0.55F;
            const float y = camera.position().y + 30.0F - phase * 52.0F;
            const float alpha = (0.42F + particleUnit(particle, 0x3307U) * 0.50F) * weather.snowIntensity;
            weatherVertices_.push_back({x, y, z, alpha});
        }
        draw(snowPipeline_, 3.5F, 1.0F);
    }
}

void Renderer::recordOverlay(VkCommandBuffer commandBuffer, const CommandConsole& console,
                             int width, int height, double currentTime) {
    const std::string_view feedback = console.feedback(currentTime);
    if (!console.active() && feedback.empty()) return;
    auto uploadAndDraw = [&](VkPipeline pipeline, float pointSize,
                             float red, float green, float blue, float alpha) {
        if (uiVertices_.empty()) return;
        const VkDeviceSize offset = appendEffectData(uiVertices_.data(), uiVertices_.size() * sizeof(UiVertex),
                                                     alignof(UiVertex));
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdBindVertexBuffers(commandBuffer, 0, 1, &effectsBuffer_.handle, &offset);
        const UiPush push{{static_cast<float>(width), static_cast<float>(height), pointSize, 0.0F},
                          {red, green, blue, alpha}};
        vkCmdPushConstants(commandBuffer, uiPipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(push), &push);
        vkCmdDraw(commandBuffer, static_cast<std::uint32_t>(uiVertices_.size()), 1, 0, 0);
        ++visibilityStats_.drawCalls;
    };
    auto background = [&](float left, float bottom, float right, float top) {
        uiVertices_ = {{left, bottom}, {right, bottom}, {right, top},
                       {left, bottom}, {right, top}, {left, top}};
        uploadAndDraw(uiTrianglePipeline_, 1.0F, 0.015F, 0.02F, 0.025F, 0.72F);
    };
    auto appendText = [&](std::string_view text, float startX, float startY, float scale) {
        const std::size_t visibleCharacters = static_cast<std::size_t>(
            std::max(1, static_cast<int>((width - 24) / (6.0F * scale))));
        if (text.size() > visibleCharacters) text.remove_prefix(text.size() - visibleCharacters);
        float cursorX = startX;
        for (const char character : text) {
            const Glyph glyph = glyphRows(character);
            for (int row = 0; row < 7; ++row) {
                for (int column = 0; column < 5; ++column) {
                    if ((glyph[static_cast<std::size_t>(row)] & (1U << (4 - column))) != 0U &&
                        uiVertices_.size() < maximumUiVertices) {
                        uiVertices_.push_back({cursorX + static_cast<float>(column) * scale,
                                               startY + static_cast<float>(6 - row) * scale});
                    }
                }
            }
            cursorX += 6.0F * scale;
        }
        return cursorX;
    };

    if (console.active()) {
        background(8.0F, 8.0F, static_cast<float>(width - 8), 51.0F);
        uiVertices_.clear();
        const float caretX = appendText(console.text(), 17.0F, 17.0F, 3.0F);
        if (std::fmod(currentTime, 1.0) < 0.55) {
            for (int row = 0; row < 7; ++row) {
                uiVertices_.push_back({caretX + 1.0F, 17.0F + static_cast<float>(row) * 3.0F});
            }
        }
        uploadAndDraw(uiPointPipeline_, 3.4F, 0.94F, 0.96F, 1.0F, 1.0F);
    }
    if (!feedback.empty()) {
        const float feedbackY = console.active() ? 64.0F : 18.0F;
        const float textWidth = std::min(static_cast<float>(width - 16),
                                         static_cast<float>(feedback.size()) * 15.0F + 14.0F);
        background(8.0F, feedbackY - 8.0F, 8.0F + textWidth, feedbackY + 23.0F);
        uiVertices_.clear();
        appendText(feedback, 15.0F, feedbackY, 2.5F);
        uploadAndDraw(uiPointPipeline_, 2.9F, 0.82F, 0.91F, 1.0F, 1.0F);
    }
}

void Renderer::render(const World& world, const Camera& camera, const WeatherRenderState& weather,
                      const CommandConsole& console, int framebufferWidth, int framebufferHeight) {
    if (framebufferWidth <= 0 || framebufferHeight <= 0) return;
    prepareCurrentFrame();
    if (swapchainExtent_.width != static_cast<std::uint32_t>(framebufferWidth) ||
        swapchainExtent_.height != static_cast<std::uint32_t>(framebufferHeight)) {
        recreateSwapchain(framebufferWidth, framebufferHeight);
    }
    FrameResources& frame = frames_[currentFrame_];
    std::uint32_t imageIndex{};
    VkResult acquire = vkAcquireNextImageKHR(device_, swapchain_, UINT64_MAX, frame.imageAvailable,
                                              VK_NULL_HANDLE, &imageIndex);
    if (acquire == VK_ERROR_OUT_OF_DATE_KHR) {
        recreateSwapchain(framebufferWidth, framebufferHeight);
        acquire = vkAcquireNextImageKHR(device_, swapchain_, UINT64_MAX, frame.imageAvailable,
                                        VK_NULL_HANDLE, &imageIndex);
    }
    if (acquire != VK_SUCCESS && acquire != VK_SUBOPTIMAL_KHR) require(acquire, "acquiring swapchain image");
    if (imageFences_[imageIndex] != VK_NULL_HANDLE) {
        require(vkWaitForFences(device_, 1, &imageFences_[imageIndex], VK_TRUE, UINT64_MAX),
                "waiting for swapchain image fence");
    }
    imageFences_[imageIndex] = frame.inFlight;
    require(vkResetFences(device_, 1, &frame.inFlight), "resetting frame fence");
    require(vkResetCommandBuffer(frame.commandBuffer, 0), "resetting command buffer");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    require(vkBeginCommandBuffer(frame.commandBuffer, &begin), "beginning command buffer");
    for (const PendingCopy copy : pendingCopies_) {
        const VkBufferCopy region{copy.sourceOffset, copy.destinationOffset, copy.size};
        vkCmdCopyBuffer(frame.commandBuffer, stagingBuffer_.handle, meshBuffer_.handle, 1, &region);
    }
    if (!pendingCopies_.empty()) {
        VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.buffer = meshBuffer_.handle;
        barrier.offset = 0;
        barrier.size = VK_WHOLE_SIZE;
        vkCmdPipelineBarrier(frame.commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 0, nullptr, 1, &barrier, 0, nullptr);
    }

    const float atmosphere = std::clamp(weather.darkness + weather.fogIntensity * 0.28F, 0.0F, 1.0F);
    const Vec3 clearSky{0.49F, 0.68F, 0.84F};
    const Vec3 stormSky{0.17F, 0.22F, 0.29F};
    Vec3 sky = clearSky * (1.0F - atmosphere) + stormSky * atmosphere;
    sky += Vec3{1.0F, 1.0F, 1.0F} * (weather.lightning * 0.42F);
    std::array<VkClearValue, 2> clears{};
    clears[0].color = {{sky.x, sky.y, sky.z, 1.0F}};
    clears[1].depthStencil = {1.0F, 0};
    VkRenderPassBeginInfo renderPass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    renderPass.renderPass = renderPass_;
    renderPass.framebuffer = framebuffers_[imageIndex];
    renderPass.renderArea.extent = swapchainExtent_;
    renderPass.clearValueCount = static_cast<std::uint32_t>(clears.size());
    renderPass.pClearValues = clears.data();
    vkCmdBeginRenderPass(frame.commandBuffer, &renderPass, VK_SUBPASS_CONTENTS_INLINE);
    const VkViewport viewport{0.0F, static_cast<float>(swapchainExtent_.height),
                              static_cast<float>(swapchainExtent_.width),
                              -static_cast<float>(swapchainExtent_.height), 0.0F, 1.0F};
    const VkRect2D scissor{{0, 0}, swapchainExtent_};
    vkCmdSetViewport(frame.commandBuffer, 0, 1, &viewport);
    vkCmdSetScissor(frame.commandBuffer, 0, 1, &scissor);

    const float aspect = static_cast<float>(swapchainExtent_.width) / static_cast<float>(swapchainExtent_.height);
    const Mat4 viewProjection = camera.projectionMatrix(aspect) * camera.viewMatrix();
    const float maximumViewDistance = static_cast<float>((world.loadRadius() + 1) * chunkSizeX);
    const float currentTime = static_cast<float>(glfwGetTime());
    TerrainPush terrainPush{
        viewProjection,
        {0.0F, 0.0F, maximumViewDistance * 0.76F, maximumViewDistance},
        {camera.position().x, camera.position().y, camera.position().z, currentTime},
        {weather.fogIntensity, weather.darkness, weather.lightning, weather.windIntensity},
    };

    visibilityStats_ = {};
    visibilityStats_.residentChunks = meshes_.size();
    visibleDrawOrder_.clear();
    const VisibilityCuller culler(viewProjection, camera.position(), maximumViewDistance);
    for (const auto& [coordinate, mesh] : meshes_) {
        (void)mesh;
        const float minimumX = static_cast<float>(coordinate.x * chunkSizeX);
        const float minimumZ = static_cast<float>(coordinate.z * chunkSizeZ);
        const AxisAlignedBox bounds{{minimumX, 0.0F, minimumZ},
                                    {minimumX + chunkSizeX + 1.0F, static_cast<float>(chunkSizeY),
                                     minimumZ + chunkSizeZ + 1.0F}};
        const CullResult result = culler.classify(bounds);
        if (result == CullResult::visible) visibleDrawOrder_.push_back(coordinate);
        else if (result == CullResult::distance) ++visibilityStats_.distanceCulledChunks;
        else ++visibilityStats_.frustumCulledChunks;
    }
    visibilityStats_.visibleChunks = visibleDrawOrder_.size();

    vkCmdBindPipeline(frame.commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, opaquePipeline_);
    for (const ChunkCoord coordinate : visibleDrawOrder_) {
        const GpuMesh& mesh = meshes_.at(coordinate);
        if (mesh.opaqueVertexCount == 0) continue;
        terrainPush.originAndFog[0] = static_cast<float>(coordinate.x * chunkSizeX);
        terrainPush.originAndFog[1] = static_cast<float>(coordinate.z * chunkSizeZ);
        vkCmdPushConstants(frame.commandBuffer, terrainPipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(terrainPush), &terrainPush);
        vkCmdBindVertexBuffers(frame.commandBuffer, 0, 1, &meshBuffer_.handle, &mesh.opaqueOffset);
        vkCmdDraw(frame.commandBuffer, mesh.opaqueVertexCount, 1, 0, 0);
        ++visibilityStats_.drawCalls;
    }

    const int cameraWorldX = static_cast<int>(std::floor(camera.position().x));
    const int cameraWorldZ = static_cast<int>(std::floor(camera.position().z));
    const ChunkCoord cameraChunk{floorDivide(cameraWorldX, chunkSizeX),
                                 floorDivide(cameraWorldZ, chunkSizeZ)};
    const bool cameraUnderground = camera.position().y <=
                                   static_cast<float>(world.surfaceHeightAt(cameraWorldX, cameraWorldZ) + 2);
    const int caveDrawRadius = cameraUnderground ? 3 : 1;
    for (const ChunkCoord coordinate : visibleDrawOrder_) {
        const int chunkDistance = std::max(std::abs(coordinate.x - cameraChunk.x),
                                           std::abs(coordinate.z - cameraChunk.z));
        const GpuMesh& mesh = meshes_.at(coordinate);
        if (mesh.caveVertexCount == 0 || chunkDistance > caveDrawRadius) continue;
        terrainPush.originAndFog[0] = static_cast<float>(coordinate.x * chunkSizeX);
        terrainPush.originAndFog[1] = static_cast<float>(coordinate.z * chunkSizeZ);
        vkCmdPushConstants(frame.commandBuffer, terrainPipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(terrainPush), &terrainPush);
        vkCmdBindVertexBuffers(frame.commandBuffer, 0, 1, &meshBuffer_.handle, &mesh.caveOffset);
        vkCmdDraw(frame.commandBuffer, mesh.caveVertexCount, 1, 0, 0);
        ++visibilityStats_.drawCalls;
    }

    waterDrawOrder_.clear();
    for (const ChunkCoord coordinate : visibleDrawOrder_) {
        if (meshes_.at(coordinate).waterVertexCount > 0) waterDrawOrder_.push_back(coordinate);
    }
    const Vec3 cameraPosition = camera.position();
    std::sort(waterDrawOrder_.begin(), waterDrawOrder_.end(), [cameraPosition](ChunkCoord a, ChunkCoord b) {
        const float ax = static_cast<float>(a.x * chunkSizeX + chunkSizeX / 2) - cameraPosition.x;
        const float az = static_cast<float>(a.z * chunkSizeZ + chunkSizeZ / 2) - cameraPosition.z;
        const float bx = static_cast<float>(b.x * chunkSizeX + chunkSizeX / 2) - cameraPosition.x;
        const float bz = static_cast<float>(b.z * chunkSizeZ + chunkSizeZ / 2) - cameraPosition.z;
        return ax * ax + az * az > bx * bx + bz * bz;
    });
    vkCmdBindPipeline(frame.commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, waterPipeline_);
    for (const ChunkCoord coordinate : waterDrawOrder_) {
        const GpuMesh& mesh = meshes_.at(coordinate);
        terrainPush.originAndFog[0] = static_cast<float>(coordinate.x * chunkSizeX);
        terrainPush.originAndFog[1] = static_cast<float>(coordinate.z * chunkSizeZ);
        vkCmdPushConstants(frame.commandBuffer, terrainPipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(terrainPush), &terrainPush);
        vkCmdBindVertexBuffers(frame.commandBuffer, 0, 1, &meshBuffer_.handle, &mesh.waterOffset);
        vkCmdDraw(frame.commandBuffer, mesh.waterVertexCount, 1, 0, 0);
        ++visibilityStats_.drawCalls;
    }
    recordWeather(frame.commandBuffer, camera, viewProjection, weather, currentTime);
    recordOverlay(frame.commandBuffer, console, framebufferWidth, framebufferHeight, currentTime);
    vkCmdEndRenderPass(frame.commandBuffer);
    require(vkEndCommandBuffer(frame.commandBuffer), "ending command buffer");

    constexpr VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &frame.imageAvailable;
    submit.pWaitDstStageMask = &waitStage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &frame.commandBuffer;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &renderFinishedSemaphores_[imageIndex];
    require(vkQueueSubmit(graphicsQueue_, 1, &submit, frame.inFlight), "submitting Vulkan frame");
    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &renderFinishedSemaphores_[imageIndex];
    present.swapchainCount = 1;
    present.pSwapchains = &swapchain_;
    present.pImageIndices = &imageIndex;
    const VkResult presented = vkQueuePresentKHR(presentQueue_, &present);
    framePrepared_ = false;
    currentFrame_ = (currentFrame_ + 1) % framesInFlight;
    if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR || acquire == VK_SUBOPTIMAL_KHR) {
        recreateSwapchain(framebufferWidth, framebufferHeight);
    } else if (presented != VK_SUCCESS) {
        require(presented, "presenting Vulkan frame");
    }
}

} // namespace eager
