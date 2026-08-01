#include "gl_api.hpp"

#include <stdexcept>

namespace eager::gl {

PFNGLGENVERTEXARRAYSPROC GenVertexArrays{};
PFNGLBINDVERTEXARRAYPROC BindVertexArray{};
PFNGLDELETEVERTEXARRAYSPROC DeleteVertexArrays{};
PFNGLGENBUFFERSPROC GenBuffers{};
PFNGLBINDBUFFERPROC BindBuffer{};
PFNGLBUFFERDATAPROC BufferData{};
PFNGLBUFFERSUBDATAPROC BufferSubData{};
PFNGLDELETEBUFFERSPROC DeleteBuffers{};
PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray{};
PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer{};
PFNGLVERTEXATTRIBIPOINTERPROC VertexAttribIPointer{};
PFNGLCREATESHADERPROC CreateShader{};
PFNGLSHADERSOURCEPROC ShaderSource{};
PFNGLCOMPILESHADERPROC CompileShader{};
PFNGLGETSHADERIVPROC GetShaderiv{};
PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog{};
PFNGLDELETESHADERPROC DeleteShader{};
PFNGLCREATEPROGRAMPROC CreateProgram{};
PFNGLATTACHSHADERPROC AttachShader{};
PFNGLLINKPROGRAMPROC LinkProgram{};
PFNGLGETPROGRAMIVPROC GetProgramiv{};
PFNGLGETPROGRAMINFOLOGPROC GetProgramInfoLog{};
PFNGLDELETEPROGRAMPROC DeleteProgram{};
PFNGLUSEPROGRAMPROC UseProgram{};
PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation{};
PFNGLUNIFORMMATRIX4FVPROC UniformMatrix4fv{};
PFNGLUNIFORM2FPROC Uniform2f{};
PFNGLUNIFORM3FPROC Uniform3f{};
PFNGLUNIFORM1FPROC Uniform1f{};
PFNGLUNIFORM1IPROC Uniform1i{};
PFNGLUNIFORM4FPROC Uniform4f{};

namespace {
template <typename Function>
void loadFunction(Function& destination, const char* name) {
    destination = reinterpret_cast<Function>(glfwGetProcAddress(name));
    if (destination == nullptr) {
        throw std::runtime_error(name);
    }
}
} // namespace

void load() {
#define EAGER_LOAD(function) loadFunction(function, "gl" #function)
    EAGER_LOAD(GenVertexArrays);
    EAGER_LOAD(BindVertexArray);
    EAGER_LOAD(DeleteVertexArrays);
    EAGER_LOAD(GenBuffers);
    EAGER_LOAD(BindBuffer);
    EAGER_LOAD(BufferData);
    EAGER_LOAD(BufferSubData);
    EAGER_LOAD(DeleteBuffers);
    EAGER_LOAD(EnableVertexAttribArray);
    EAGER_LOAD(VertexAttribPointer);
    EAGER_LOAD(VertexAttribIPointer);
    EAGER_LOAD(CreateShader);
    EAGER_LOAD(ShaderSource);
    EAGER_LOAD(CompileShader);
    EAGER_LOAD(GetShaderiv);
    EAGER_LOAD(GetShaderInfoLog);
    EAGER_LOAD(DeleteShader);
    EAGER_LOAD(CreateProgram);
    EAGER_LOAD(AttachShader);
    EAGER_LOAD(LinkProgram);
    EAGER_LOAD(GetProgramiv);
    EAGER_LOAD(GetProgramInfoLog);
    EAGER_LOAD(DeleteProgram);
    EAGER_LOAD(UseProgram);
    EAGER_LOAD(GetUniformLocation);
    EAGER_LOAD(UniformMatrix4fv);
    EAGER_LOAD(Uniform2f);
    EAGER_LOAD(Uniform3f);
    EAGER_LOAD(Uniform1f);
    EAGER_LOAD(Uniform1i);
    EAGER_LOAD(Uniform4f);
#undef EAGER_LOAD
}

} // namespace eager::gl
