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
layout(location = 0) in uvec4 aPositionMaterial;
layout(location = 1) in ivec4 aNormalAmbient;

uniform mat4 uViewProjection;
uniform vec2 uChunkOrigin;

out vec3 vColor;
out vec3 vNormal;
out float vAmbient;
out float vDistance;

void main() {
    vec3 worldPosition = vec3(float(aPositionMaterial.x) + uChunkOrigin.x,
                              float(aPositionMaterial.y),
                              float(aPositionMaterial.z) + uChunkOrigin.y);
    uint material = aPositionMaterial.w;
    vec3 normal = vec3(aNormalAmbient.xyz);
    float heightFactor = clamp(worldPosition.y / 72.0, 0.0, 1.0);
    vec3 color;
    if (material == 1u) {
        color = normal.y > 0.5 ? vec3(0.24, 0.62, 0.16) : vec3(0.31, 0.38, 0.13);
    } else if (material == 2u) {
        color = vec3(0.43, 0.30, 0.17);
    } else {
        color = mix(vec3(0.20, 0.21, 0.23), vec3(0.48, 0.49, 0.50), heightFactor);
    }
    vColor = color;
    vNormal = normal;
    vAmbient = float(aNormalAmbient.w) / 127.0;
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
out vec4 fragmentColor;

void main() {
    vec3 sunDirection = normalize(vec3(0.45, 0.82, 0.34));
    float diffuse = 0.38 + 0.62 * max(dot(normalize(vNormal), sunDirection), 0.0);
    vec3 lit = vColor * diffuse * vAmbient;
    vec3 fogColor = vec3(0.52, 0.70, 0.84);
    float fog = smoothstep(180.0, 300.0, max(vDistance, 0.0));
    fragmentColor = vec4(mix(lit, fogColor, fog), 1.0);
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
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    meshes_.reserve(128);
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
    gl::DeleteBuffers(1, &iterator->second.vbo);
    gl::DeleteVertexArrays(1, &iterator->second.vao);
    gpuMeshBytes_ -= iterator->second.bytes;
    meshes_.erase(iterator);
}

void Renderer::upload(ChunkCoord coordinate, const ChunkMesh& mesh) {
    erase(coordinate);
    if (mesh.vertices.empty()) {
        return;
    }
    GpuMesh gpuMesh{};
    gpuMesh.vertexCount = static_cast<GLsizei>(mesh.vertices.size());
    gpuMesh.bytes = mesh.bytes();
    gl::GenVertexArrays(1, &gpuMesh.vao);
    gl::GenBuffers(1, &gpuMesh.vbo);
    gl::BindVertexArray(gpuMesh.vao);
    gl::BindBuffer(GL_ARRAY_BUFFER, gpuMesh.vbo);
    gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(gpuMesh.bytes), mesh.vertices.data(), GL_STATIC_DRAW);
    gl::EnableVertexAttribArray(0);
    gl::VertexAttribIPointer(0, 4, GL_UNSIGNED_BYTE, sizeof(Vertex), nullptr);
    gl::EnableVertexAttribArray(1);
    gl::VertexAttribIPointer(1, 4, GL_BYTE, sizeof(Vertex), reinterpret_cast<const void*>(4));
    gl::BindVertexArray(0);
    gpuMeshBytes_ += gpuMesh.bytes;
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
        const std::size_t oldBytes = old == meshes_.end() ? 0 : old->second.bytes;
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
    for (const auto& [coordinate, mesh] : meshes_) {
        gl::Uniform2f(chunkOriginLocation_, static_cast<float>(coordinate.x * chunkSizeX),
                      static_cast<float>(coordinate.z * chunkSizeZ));
        gl::BindVertexArray(mesh.vao);
        glDrawArrays(GL_TRIANGLES, 0, mesh.vertexCount);
    }
    gl::BindVertexArray(0);
}

} // namespace eager
