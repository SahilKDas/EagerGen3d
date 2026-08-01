#include "renderer.hpp"

#include "world.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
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
        worldPosition.y += sin(worldPosition.x * 0.31 + uTime * 0.85) * 0.035;
        worldPosition.y += sin(worldPosition.z * 0.23 - uTime * 0.62) * 0.025;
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
out vec4 fragmentColor;

void main() {
    vec3 sunDirection = normalize(vec3(0.45, 0.82, 0.34));
    vec3 normal = normalize(vNormal);
    vec3 viewDirection = normalize(uCameraPosition - vWorldPosition);
    float diffuse = 0.46 + 0.54 * max(dot(normal, sunDirection), 0.0);
    vec3 lit = vColor * diffuse * vAmbient;
    float alpha = 1.0;
    if (vMaterial == 4u) {
        float shimmer = sin(vWorldPosition.x * 0.45 + vWorldPosition.z * 0.37 + uTime * 1.5) * 0.035;
        float specular = pow(max(dot(reflect(-sunDirection, normal), viewDirection), 0.0), 48.0);
        float fresnel = pow(1.0 - max(dot(viewDirection, normal), 0.0), 3.0);
        lit = vColor * (0.72 + shimmer) + vec3(0.68, 0.86, 0.94) * specular * 0.75;
        lit = mix(lit, vec3(0.18, 0.52, 0.72), fresnel * 0.35);
        alpha = mix(0.62, 0.78, fresnel);
    } else if (vMaterial == 6u) {
        float snowGlint = pow(max(dot(reflect(-sunDirection, normal), viewDirection), 0.0), 24.0);
        lit += vec3(0.22, 0.25, 0.28) * snowGlint;
    }
    vec3 fogColor = vec3(0.49, 0.68, 0.84);
    float fog = smoothstep(180.0, 300.0, max(vDistance, 0.0));
    fragmentColor = vec4(mix(lit, fogColor, fog), mix(alpha, 1.0, fog));
}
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

} // namespace

Renderer::Renderer() {
    gl::load();
    program_ = compileProgram();
    viewProjectionLocation_ = gl::GetUniformLocation(program_, "uViewProjection");
    chunkOriginLocation_ = gl::GetUniformLocation(program_, "uChunkOrigin");
    cameraPositionLocation_ = gl::GetUniformLocation(program_, "uCameraPosition");
    timeLocation_ = gl::GetUniformLocation(program_, "uTime");
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    meshes_.reserve(128);
    waterDrawOrder_.reserve(128);
}

Renderer::~Renderer() {
    while (!meshes_.empty()) {
        erase(meshes_.begin()->first);
    }
    if (program_ != 0) {
        gl::DeleteProgram(program_);
    }
}

GLuint Renderer::compileProgram() const {
    const GLuint vertexShader = compileShader(GL_VERTEX_SHADER, vertexShaderSource);
    const GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, fragmentShaderSource);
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

void Renderer::updateMeshes(World& world, int meshBuildBudget) {
    for (auto iterator = meshes_.begin(); iterator != meshes_.end();) {
        if (!world.chunks().contains(iterator->first)) {
            const ChunkCoord coordinate = iterator->first;
            ++iterator;
            erase(coordinate);
        } else {
            ++iterator;
        }
    }

    int built = 0;
    for (auto& [coordinate, chunk] : world.chunks()) {
        if (built >= meshBuildBudget || !chunk->meshDirty) {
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

void Renderer::render(const World&, const Camera& camera, int framebufferWidth, int framebufferHeight) {
    if (framebufferWidth <= 0 || framebufferHeight <= 0) {
        return;
    }
    glViewport(0, 0, framebufferWidth, framebufferHeight);
    glClearColor(0.52F, 0.70F, 0.84F, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl::UseProgram(program_);
    const float aspect = static_cast<float>(framebufferWidth) / static_cast<float>(framebufferHeight);
    const Mat4 viewProjection = camera.projectionMatrix(aspect) * camera.viewMatrix();
    gl::UniformMatrix4fv(viewProjectionLocation_, 1, GL_FALSE, viewProjection.data());
    gl::Uniform3f(cameraPositionLocation_, camera.position().x, camera.position().y, camera.position().z);
    gl::Uniform1f(timeLocation_, static_cast<float>(glfwGetTime()));
    for (const auto& [coordinate, mesh] : meshes_) {
        if (mesh.opaque.vertexCount == 0) {
            continue;
        }
        gl::Uniform2f(chunkOriginLocation_, static_cast<float>(coordinate.x * chunkSizeX),
                      static_cast<float>(coordinate.z * chunkSizeZ));
        gl::BindVertexArray(mesh.opaque.vao);
        glDrawArrays(GL_TRIANGLES, 0, mesh.opaque.vertexCount);
    }

    waterDrawOrder_.clear();
    for (const auto& [coordinate, mesh] : meshes_) {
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
    }
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    gl::BindVertexArray(0);
}

} // namespace eager
