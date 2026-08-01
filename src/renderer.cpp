#include "renderer.hpp"

#include "world.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace eager {
namespace {

constexpr const char* vertexShaderSource = R"GLSL(
#version 330 core
layout(location = 0) in uvec2 aHorizontalPosition;
layout(location = 1) in uint aHeight;
layout(location = 2) in uint aMaterial;
layout(location = 3) in ivec3 aNormal;

uniform mat4 uViewProjection;
uniform vec2 uChunkOrigin;
uniform float uTime;
uniform float uWindIntensity;

out vec3 vColor;
out vec3 vNormal;
out float vAmbient;
out float vDistance;
out vec3 vWorldPosition;
flat out uint vMaterial;

void main() {
    vec3 worldPosition = vec3(float(aHorizontalPosition.x) + uChunkOrigin.x,
                              float(aHeight),
                              float(aHorizontalPosition.y) + uChunkOrigin.y);
    uint material = aMaterial;
    vec3 normal = vec3(aNormal);
    if (material == 4u && worldPosition.y > 52.5) {
        float waveScale = 1.0 + uWindIntensity * 1.8;
        worldPosition.y += sin(worldPosition.x * 0.31 + uTime * (0.85 + uWindIntensity)) * 0.035 * waveScale;
        worldPosition.y += sin(worldPosition.z * 0.23 - uTime * 0.62) * 0.025 * waveScale;
    }
    float heightFactor = clamp(worldPosition.y / 72.0, 0.0, 1.0);
    float variation = fract(sin(dot(worldPosition.xz, vec2(12.9898, 78.233))) * 43758.5453);
    vec3 color;
    if (material == 1u) {
        color = normal.y > 0.5 ? mix(vec3(0.17, 0.46, 0.10), vec3(0.30, 0.67, 0.17), variation)
                               : vec3(0.30, 0.35, 0.12);
    } else if (material == 2u) {
        color = mix(vec3(0.34, 0.22, 0.11), vec3(0.48, 0.32, 0.16), variation);
    } else if (material == 3u) {
        color = mix(vec3(0.20, 0.21, 0.23), vec3(0.48, 0.49, 0.50), heightFactor);
    } else if (material == 4u) {
        color = mix(vec3(0.035, 0.22, 0.37), vec3(0.08, 0.42, 0.62), variation);
    } else if (material == 5u) {
        color = mix(vec3(0.68, 0.55, 0.30), vec3(0.88, 0.75, 0.45), variation);
    } else if (material == 6u) {
        color = mix(vec3(0.69, 0.78, 0.82), vec3(0.94, 0.97, 0.98), normal.y * 0.5 + 0.5);
    } else if (material == 7u) {
        color = normal.y > 0.5 ? vec3(0.44, 0.29, 0.12) : vec3(0.31, 0.18, 0.07);
    } else if (material == 8u) {
        color = mix(vec3(0.07, 0.28, 0.06), vec3(0.18, 0.48, 0.10), variation);
    } else if (material == 9u) {
        color = mix(vec3(0.33, 0.34, 0.35), vec3(0.51, 0.47, 0.39), variation);
    } else {
        color = mix(vec3(0.08, 0.35, 0.12), vec3(0.15, 0.53, 0.20), variation);
    }
    vColor = color;
    vNormal = normal;
    vAmbient = normal.y > 0.5 ? 1.0 : (normal.y < -0.5 ? 0.59 : 0.80);
    vWorldPosition = worldPosition;
    vMaterial = material;
    vec4 clipPosition = uViewProjection * vec4(worldPosition, 1.0);
    gl_Position = clipPosition;
    vDistance = clipPosition.w;
}
)GLSL";

constexpr const char* fragmentShaderSource = R"GLSL(
#version 330 core
in vec3 vColor;
in vec3 vNormal;
in float vAmbient;
in float vDistance;
in vec3 vWorldPosition;
flat in uint vMaterial;
uniform vec3 uCameraPosition;
uniform float uTime;
uniform float uFogIntensity;
uniform float uDarkness;
uniform float uLightning;
uniform float uRenderFogStart;
uniform float uRenderFogEnd;
out vec4 fragmentColor;

void main() {
    vec3 sunDirection = normalize(vec3(0.45, 0.82, 0.34));
    vec3 normal = normalize(vNormal);
    vec3 viewDirection = normalize(uCameraPosition - vWorldPosition);
    float diffuse = 0.46 + 0.54 * max(dot(normal, sunDirection), 0.0);
    float weatherLight = (1.0 - uDarkness * 0.62) + uLightning * 0.85;
    vec3 lit = vColor * diffuse * vAmbient * weatherLight;
    float alpha = 1.0;
    if (vMaterial == 4u) {
        float shimmer = sin(vWorldPosition.x * 0.45 + vWorldPosition.z * 0.37 + uTime * 1.5) * 0.035;
        float specular = pow(max(dot(reflect(-sunDirection, normal), viewDirection), 0.0), 48.0);
        float fresnel = pow(1.0 - max(dot(viewDirection, normal), 0.0), 3.0);
        lit = (vColor * (0.72 + shimmer) + vec3(0.68, 0.86, 0.94) * specular * 0.75) * weatherLight;
        lit = mix(lit, vec3(0.18, 0.52, 0.72), fresnel * 0.35);
        alpha = mix(0.62, 0.78, fresnel);
    } else if (vMaterial == 6u) {
        float snowGlint = pow(max(dot(reflect(-sunDirection, normal), viewDirection), 0.0), 24.0);
        lit += vec3(0.22, 0.25, 0.28) * snowGlint;
    }
    vec3 clearFog = vec3(0.49, 0.68, 0.84);
    vec3 stormFog = vec3(0.22, 0.27, 0.32) + vec3(uLightning * 0.42);
    vec3 fogColor = mix(clearFog, stormFog, clamp(uDarkness + uFogIntensity * 0.35, 0.0, 1.0));
    float fogStart = mix(uRenderFogStart, 18.0, uFogIntensity);
    float fogEnd = mix(uRenderFogEnd, 72.0, uFogIntensity);
    float fog = smoothstep(fogStart, fogEnd, max(vDistance, 0.0));
    fragmentColor = vec4(mix(lit, fogColor, fog), mix(alpha, 1.0, fog));
}
)GLSL";

constexpr const char* weatherVertexShaderSource = R"GLSL(
#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in float aAlpha;
uniform mat4 uViewProjection;
uniform float uPointSize;
out float vAlpha;
void main() {
    gl_Position = uViewProjection * vec4(aPosition, 1.0);
    gl_PointSize = uPointSize;
    vAlpha = aAlpha;
}
)GLSL";

constexpr const char* weatherFragmentShaderSource = R"GLSL(
#version 330 core
in float vAlpha;
uniform int uWeatherKind;
out vec4 fragmentColor;
void main() {
    if (uWeatherKind == 1) {
        vec2 point = gl_PointCoord * 2.0 - 1.0;
        float radius = length(point);
        if (radius > 1.0) discard;
        fragmentColor = vec4(0.92, 0.96, 1.0, vAlpha * (1.0 - smoothstep(0.65, 1.0, radius)));
    } else {
        fragmentColor = vec4(0.55, 0.74, 0.92, vAlpha);
    }
}
)GLSL";

constexpr const char* uiVertexShaderSource = R"GLSL(
#version 330 core
layout(location = 0) in vec2 aPosition;
uniform vec2 uScreenSize;
uniform float uPointSize;
void main() {
    vec2 normalized = aPosition / uScreenSize;
    gl_Position = vec4(normalized * 2.0 - 1.0, 0.0, 1.0);
    gl_PointSize = uPointSize;
}
)GLSL";

constexpr const char* uiFragmentShaderSource = R"GLSL(
#version 330 core
uniform vec4 uColor;
out vec4 fragmentColor;
void main() { fragmentColor = uColor; }
)GLSL";

GLuint compileShader(GLenum type, const char* source) {
    const GLuint shader = gl::CreateShader(type);
    gl::ShaderSource(shader, 1, &source, nullptr);
    gl::CompileShader(shader);
    GLint success{};
    gl::GetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (success != GL_TRUE) {
        std::array<char, 2048> log{};
        gl::GetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
        gl::DeleteShader(shader);
        throw std::runtime_error(std::string("shader compilation failed: ") + log.data());
    }
    return shader;
}

GLuint linkProgram(const char* vertexSource, const char* fragmentSource) {
    const GLuint vertexShader = compileShader(GL_VERTEX_SHADER, vertexSource);
    const GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, fragmentSource);
    const GLuint program = gl::CreateProgram();
    gl::AttachShader(program, vertexShader);
    gl::AttachShader(program, fragmentShader);
    gl::LinkProgram(program);
    gl::DeleteShader(vertexShader);
    gl::DeleteShader(fragmentShader);
    GLint success{};
    gl::GetProgramiv(program, GL_LINK_STATUS, &success);
    if (success != GL_TRUE) {
        std::array<char, 2048> log{};
        gl::GetProgramInfoLog(program, static_cast<GLsizei>(log.size()), nullptr, log.data());
        gl::DeleteProgram(program);
        throw std::runtime_error(std::string("shader program link failed: ") + log.data());
    }
    return program;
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

Renderer::Renderer() {
    gl::load();
    program_ = compileProgram();
    viewProjectionLocation_ = gl::GetUniformLocation(program_, "uViewProjection");
    chunkOriginLocation_ = gl::GetUniformLocation(program_, "uChunkOrigin");
    cameraPositionLocation_ = gl::GetUniformLocation(program_, "uCameraPosition");
    timeLocation_ = gl::GetUniformLocation(program_, "uTime");
    fogIntensityLocation_ = gl::GetUniformLocation(program_, "uFogIntensity");
    darknessLocation_ = gl::GetUniformLocation(program_, "uDarkness");
    lightningLocation_ = gl::GetUniformLocation(program_, "uLightning");
    windIntensityLocation_ = gl::GetUniformLocation(program_, "uWindIntensity");
    renderFogStartLocation_ = gl::GetUniformLocation(program_, "uRenderFogStart");
    renderFogEndLocation_ = gl::GetUniformLocation(program_, "uRenderFogEnd");
    createEffectsResources();
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_PROGRAM_POINT_SIZE);
    meshes_.reserve(2'500);
    waterDrawOrder_.reserve(2'500);
    meshBuildOrder_.reserve(2'500);
    visibleDrawOrder_.reserve(2'500);
}

Renderer::~Renderer() {
    while (!meshes_.empty()) {
        erase(meshes_.begin()->first);
    }
    if (program_ != 0) {
        gl::DeleteProgram(program_);
    }
    if (weatherVbo_ != 0) gl::DeleteBuffers(1, &weatherVbo_);
    if (weatherVao_ != 0) gl::DeleteVertexArrays(1, &weatherVao_);
    if (weatherProgram_ != 0) gl::DeleteProgram(weatherProgram_);
    if (uiVbo_ != 0) gl::DeleteBuffers(1, &uiVbo_);
    if (uiVao_ != 0) gl::DeleteVertexArrays(1, &uiVao_);
    if (uiProgram_ != 0) gl::DeleteProgram(uiProgram_);
}

GLuint Renderer::compileProgram() const {
    return linkProgram(vertexShaderSource, fragmentShaderSource);
}

void Renderer::createEffectsResources() {
    weatherProgram_ = linkProgram(weatherVertexShaderSource, weatherFragmentShaderSource);
    weatherViewProjectionLocation_ = gl::GetUniformLocation(weatherProgram_, "uViewProjection");
    weatherPointSizeLocation_ = gl::GetUniformLocation(weatherProgram_, "uPointSize");
    weatherKindLocation_ = gl::GetUniformLocation(weatherProgram_, "uWeatherKind");
    gl::GenVertexArrays(1, &weatherVao_);
    gl::GenBuffers(1, &weatherVbo_);
    gl::BindVertexArray(weatherVao_);
    gl::BindBuffer(GL_ARRAY_BUFFER, weatherVbo_);
    gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(maximumWeatherVertices * sizeof(WeatherVertex)),
                   nullptr, GL_DYNAMIC_DRAW);
    gl::EnableVertexAttribArray(0);
    gl::VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(WeatherVertex), nullptr);
    gl::EnableVertexAttribArray(1);
    gl::VertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(WeatherVertex),
                            reinterpret_cast<const void*>(offsetof(WeatherVertex, alpha)));

    uiProgram_ = linkProgram(uiVertexShaderSource, uiFragmentShaderSource);
    uiScreenSizeLocation_ = gl::GetUniformLocation(uiProgram_, "uScreenSize");
    uiPointSizeLocation_ = gl::GetUniformLocation(uiProgram_, "uPointSize");
    uiColorLocation_ = gl::GetUniformLocation(uiProgram_, "uColor");
    gl::GenVertexArrays(1, &uiVao_);
    gl::GenBuffers(1, &uiVbo_);
    gl::BindVertexArray(uiVao_);
    gl::BindBuffer(GL_ARRAY_BUFFER, uiVbo_);
    gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(maximumUiVertices * sizeof(UiVertex)), nullptr,
                   GL_DYNAMIC_DRAW);
    gl::EnableVertexAttribArray(0);
    gl::VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(UiVertex), nullptr);
    gl::BindVertexArray(0);

    weatherVertices_.reserve(maximumWeatherVertices);
    uiVertices_.reserve(maximumUiVertices);
}

void Renderer::erase(ChunkCoord coordinate) {
    const auto iterator = meshes_.find(coordinate);
    if (iterator == meshes_.end()) {
        return;
    }
    const std::size_t removedBytes = iterator->second.bytes();
    deleteBuffer(iterator->second.opaque);
    deleteBuffer(iterator->second.water);
    gpuMeshBytes_ -= removedBytes;
    meshes_.erase(iterator);
}

void Renderer::deleteBuffer(GpuBuffer& buffer) {
    if (buffer.vbo != 0) {
        gl::DeleteBuffers(1, &buffer.vbo);
    }
    if (buffer.vao != 0) {
        gl::DeleteVertexArrays(1, &buffer.vao);
    }
    buffer = {};
}

void Renderer::uploadBuffer(GpuBuffer& destination, const std::vector<Vertex>& vertices) {
    if (vertices.empty()) {
        return;
    }
    destination.vertexCount = static_cast<GLsizei>(vertices.size());
    destination.bytes = vertices.size() * sizeof(Vertex);
    gl::GenVertexArrays(1, &destination.vao);
    gl::GenBuffers(1, &destination.vbo);
    gl::BindVertexArray(destination.vao);
    gl::BindBuffer(GL_ARRAY_BUFFER, destination.vbo);
    gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(destination.bytes), vertices.data(), GL_STATIC_DRAW);
    gl::EnableVertexAttribArray(0);
    gl::VertexAttribIPointer(0, 2, GL_UNSIGNED_BYTE, sizeof(Vertex), nullptr);
    gl::EnableVertexAttribArray(1);
    gl::VertexAttribIPointer(1, 1, GL_UNSIGNED_SHORT, sizeof(Vertex), reinterpret_cast<const void*>(2));
    gl::EnableVertexAttribArray(2);
    gl::VertexAttribIPointer(2, 1, GL_UNSIGNED_BYTE, sizeof(Vertex), reinterpret_cast<const void*>(4));
    gl::EnableVertexAttribArray(3);
    gl::VertexAttribIPointer(3, 3, GL_BYTE, sizeof(Vertex), reinterpret_cast<const void*>(5));
    gl::BindVertexArray(0);
}

void Renderer::upload(ChunkCoord coordinate, const ChunkMesh& mesh) {
    erase(coordinate);
    if (mesh.vertexCount() == 0) {
        return;
    }
    GpuMesh gpuMesh{};
    uploadBuffer(gpuMesh.opaque, mesh.opaqueVertices);
    uploadBuffer(gpuMesh.water, mesh.waterVertices);
    gpuMeshBytes_ += gpuMesh.bytes();
    meshes_.emplace(coordinate, gpuMesh);
}

void Renderer::updateMeshes(World& world, const Vec3& cameraPosition, int meshBuildBudget) {
    for (auto iterator = meshes_.begin(); iterator != meshes_.end();) {
        if (!world.chunks().contains(iterator->first)) {
            const ChunkCoord coordinate = iterator->first;
            ++iterator;
            erase(coordinate);
        } else {
            ++iterator;
        }
    }

    meshBuildOrder_.clear();
    for (const auto& [coordinate, chunk] : world.chunks()) {
        if (chunk->meshDirty) {
            meshBuildOrder_.push_back(coordinate);
        }
    }
    std::sort(meshBuildOrder_.begin(), meshBuildOrder_.end(), [cameraPosition](ChunkCoord a, ChunkCoord b) {
        const float ax = static_cast<float>(a.x * chunkSizeX + chunkSizeX / 2) - cameraPosition.x;
        const float az = static_cast<float>(a.z * chunkSizeZ + chunkSizeZ / 2) - cameraPosition.z;
        const float bx = static_cast<float>(b.x * chunkSizeX + chunkSizeX / 2) - cameraPosition.x;
        const float bz = static_cast<float>(b.z * chunkSizeZ + chunkSizeZ / 2) - cameraPosition.z;
        return ax * ax + az * az < bx * bx + bz * bz;
    });

    int built = 0;
    for (const ChunkCoord coordinate : meshBuildOrder_) {
        if (built >= meshBuildBudget) {
            break;
        }
        Chunk* chunk = world.findChunk(coordinate);
        if (chunk == nullptr || !chunk->meshDirty) {
            continue;
        }
        mesher_.buildInto(*chunk, world, scratchMesh_);
        const auto old = meshes_.find(coordinate);
        const std::size_t oldBytes = old == meshes_.end() ? 0 : old->second.bytes();
        if (gpuMeshBytes_ - oldBytes + scratchMesh_.bytes() > gpuMeshBudgetBytes) {
            continue;
        }
        if (scratchMesh_.capacityExceeded) {
            std::cerr << "warning: mesh vertex cap reached for chunk " << coordinate.x << ',' << coordinate.z << '\n';
        }
        upload(coordinate, scratchMesh_);
        chunk->meshDirty = false;
        ++built;
    }
}

void Renderer::renderWeather(const Camera& camera, const Mat4& viewProjection,
                             const WeatherRenderState& weather, float currentTime) {
    if (weather.rainIntensity <= 0.001F && weather.snowIntensity <= 0.001F) {
        return;
    }
    gl::UseProgram(weatherProgram_);
    gl::UniformMatrix4fv(weatherViewProjectionLocation_, 1, GL_FALSE, viewProjection.data());
    gl::BindVertexArray(weatherVao_);
    gl::BindBuffer(GL_ARRAY_BUFFER, weatherVbo_);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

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
        gl::BufferSubData(GL_ARRAY_BUFFER, 0,
                          static_cast<GLsizeiptr>(weatherVertices_.size() * sizeof(WeatherVertex)),
                          weatherVertices_.data());
        gl::Uniform1f(weatherPointSizeLocation_, 1.0F);
        gl::Uniform1i(weatherKindLocation_, 0);
        glLineWidth(weather.stormIntensity > 0.5F ? 1.4F : 1.0F);
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(weatherVertices_.size()));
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
        gl::BufferSubData(GL_ARRAY_BUFFER, 0,
                          static_cast<GLsizeiptr>(weatherVertices_.size() * sizeof(WeatherVertex)),
                          weatherVertices_.data());
        gl::Uniform1f(weatherPointSizeLocation_, 3.5F);
        gl::Uniform1i(weatherKindLocation_, 1);
        glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(weatherVertices_.size()));
    }

    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    gl::BindVertexArray(0);
}

void Renderer::renderOverlay(const CommandConsole& console, int width, int height, double currentTime) {
    const std::string_view feedback = console.feedback(currentTime);
    if (!console.active() && feedback.empty()) {
        return;
    }
    gl::UseProgram(uiProgram_);
    gl::Uniform2f(uiScreenSizeLocation_, static_cast<float>(width), static_cast<float>(height));
    gl::BindVertexArray(uiVao_);
    gl::BindBuffer(GL_ARRAY_BUFFER, uiVbo_);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    auto uploadAndDraw = [&](GLenum primitive, float pointSize, float red, float green, float blue, float alpha) {
        if (uiVertices_.empty()) return;
        gl::BufferSubData(GL_ARRAY_BUFFER, 0,
                          static_cast<GLsizeiptr>(uiVertices_.size() * sizeof(UiVertex)), uiVertices_.data());
        gl::Uniform1f(uiPointSizeLocation_, pointSize);
        gl::Uniform4f(uiColorLocation_, red, green, blue, alpha);
        glDrawArrays(primitive, 0, static_cast<GLsizei>(uiVertices_.size()));
    };
    auto background = [&](float left, float bottom, float right, float top) {
        uiVertices_ = {{left, bottom}, {right, bottom}, {right, top},
                       {left, bottom}, {right, top}, {left, top}};
        uploadAndDraw(GL_TRIANGLES, 1.0F, 0.015F, 0.02F, 0.025F, 0.72F);
    };
    auto appendText = [&](std::string_view text, float startX, float startY, float scale) {
        const std::size_t visibleCharacters = std::max(1, static_cast<int>((width - 24) / (6.0F * scale)));
        if (text.size() > visibleCharacters) {
            text.remove_prefix(text.size() - visibleCharacters);
        }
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
        uploadAndDraw(GL_POINTS, 3.4F, 0.94F, 0.96F, 1.0F, 1.0F);
    }
    if (!feedback.empty()) {
        const float feedbackY = console.active() ? 64.0F : 18.0F;
        const float textWidth = std::min(static_cast<float>(width - 16),
                                         static_cast<float>(feedback.size()) * 15.0F + 14.0F);
        background(8.0F, feedbackY - 8.0F, 8.0F + textWidth, feedbackY + 23.0F);
        uiVertices_.clear();
        appendText(feedback, 15.0F, feedbackY, 2.5F);
        uploadAndDraw(GL_POINTS, 2.9F, 0.82F, 0.91F, 1.0F, 1.0F);
    }

    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    gl::BindVertexArray(0);
}

void Renderer::render(const World& world, const Camera& camera, const WeatherRenderState& weather,
                      const CommandConsole& console, int framebufferWidth, int framebufferHeight) {
    if (framebufferWidth <= 0 || framebufferHeight <= 0) {
        return;
    }
    glViewport(0, 0, framebufferWidth, framebufferHeight);
    const float atmosphere = std::clamp(weather.darkness + weather.fogIntensity * 0.28F, 0.0F, 1.0F);
    const Vec3 clearSky{0.49F, 0.68F, 0.84F};
    const Vec3 stormSky{0.17F, 0.22F, 0.29F};
    Vec3 sky = clearSky * (1.0F - atmosphere) + stormSky * atmosphere;
    sky += Vec3{1.0F, 1.0F, 1.0F} * (weather.lightning * 0.42F);
    glClearColor(sky.x, sky.y, sky.z, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl::UseProgram(program_);
    const float aspect = static_cast<float>(framebufferWidth) / static_cast<float>(framebufferHeight);
    const Mat4 viewProjection = camera.projectionMatrix(aspect) * camera.viewMatrix();
    gl::UniformMatrix4fv(viewProjectionLocation_, 1, GL_FALSE, viewProjection.data());
    gl::Uniform3f(cameraPositionLocation_, camera.position().x, camera.position().y, camera.position().z);
    const float currentTime = static_cast<float>(glfwGetTime());
    gl::Uniform1f(timeLocation_, currentTime);
    gl::Uniform1f(fogIntensityLocation_, weather.fogIntensity);
    gl::Uniform1f(darknessLocation_, weather.darkness);
    gl::Uniform1f(lightningLocation_, weather.lightning);
    gl::Uniform1f(windIntensityLocation_, weather.windIntensity);
    const float maximumViewDistance = static_cast<float>((world.loadRadius() + 1) * chunkSizeX);
    gl::Uniform1f(renderFogStartLocation_, maximumViewDistance * 0.76F);
    gl::Uniform1f(renderFogEndLocation_, maximumViewDistance);

    visibilityStats_ = {};
    visibilityStats_.residentChunks = meshes_.size();
    visibleDrawOrder_.clear();
    const VisibilityCuller culler(viewProjection, camera.position(), maximumViewDistance);
    for (const auto& [coordinate, mesh] : meshes_) {
        (void)mesh;
        const float minimumX = static_cast<float>(coordinate.x * chunkSizeX);
        const float minimumZ = static_cast<float>(coordinate.z * chunkSizeZ);
        const AxisAlignedBox bounds{{minimumX, 0.0F, minimumZ},
                                    {minimumX + chunkSizeX, static_cast<float>(chunkSizeY),
                                     minimumZ + chunkSizeZ}};
        const CullResult result = culler.classify(bounds);
        if (result == CullResult::visible) {
            visibleDrawOrder_.push_back(coordinate);
        } else if (result == CullResult::distance) {
            ++visibilityStats_.distanceCulledChunks;
        } else {
            ++visibilityStats_.frustumCulledChunks;
        }
    }
    visibilityStats_.visibleChunks = visibleDrawOrder_.size();

    for (const ChunkCoord coordinate : visibleDrawOrder_) {
        const GpuMesh& mesh = meshes_.at(coordinate);
        if (mesh.opaque.vertexCount == 0) {
            continue;
        }
        gl::Uniform2f(chunkOriginLocation_, static_cast<float>(coordinate.x * chunkSizeX),
                      static_cast<float>(coordinate.z * chunkSizeZ));
        gl::BindVertexArray(mesh.opaque.vao);
        glDrawArrays(GL_TRIANGLES, 0, mesh.opaque.vertexCount);
        ++visibilityStats_.drawCalls;
    }

    waterDrawOrder_.clear();
    for (const ChunkCoord coordinate : visibleDrawOrder_) {
        const GpuMesh& mesh = meshes_.at(coordinate);
        if (mesh.water.vertexCount > 0) {
            waterDrawOrder_.push_back(coordinate);
        }
    }
    const Vec3 cameraPosition = camera.position();
    std::sort(waterDrawOrder_.begin(), waterDrawOrder_.end(), [cameraPosition](ChunkCoord a, ChunkCoord b) {
        const float ax = static_cast<float>(a.x * chunkSizeX + chunkSizeX / 2) - cameraPosition.x;
        const float az = static_cast<float>(a.z * chunkSizeZ + chunkSizeZ / 2) - cameraPosition.z;
        const float bx = static_cast<float>(b.x * chunkSizeX + chunkSizeX / 2) - cameraPosition.x;
        const float bz = static_cast<float>(b.z * chunkSizeZ + chunkSizeZ / 2) - cameraPosition.z;
        return ax * ax + az * az > bx * bx + bz * bz;
    });
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    for (const ChunkCoord coordinate : waterDrawOrder_) {
        const GpuMesh& mesh = meshes_.at(coordinate);
        gl::Uniform2f(chunkOriginLocation_, static_cast<float>(coordinate.x * chunkSizeX),
                      static_cast<float>(coordinate.z * chunkSizeZ));
        gl::BindVertexArray(mesh.water.vao);
        glDrawArrays(GL_TRIANGLES, 0, mesh.water.vertexCount);
        ++visibilityStats_.drawCalls;
    }
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    gl::BindVertexArray(0);
    renderWeather(camera, viewProjection, weather, currentTime);
    renderOverlay(console, framebufferWidth, framebufferHeight, currentTime);
}

} // namespace eager
