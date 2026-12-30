#include "gl_loader.hpp"

#include <SDL3/SDL_video.h>

namespace vn {

PFNGLACTIVETEXTUREPROC p_glActiveTexture = nullptr;
PFNGLATTACHSHADERPROC p_glAttachShader = nullptr;
PFNGLBINDBUFFERPROC p_glBindBuffer = nullptr;
PFNGLBINDVERTEXARRAYPROC p_glBindVertexArray = nullptr;
PFNGLBUFFERDATAPROC p_glBufferData = nullptr;
PFNGLBUFFERSUBDATAPROC p_glBufferSubData = nullptr;
PFNGLCOMPILESHADERPROC p_glCompileShader = nullptr;
PFNGLCREATEPROGRAMPROC p_glCreateProgram = nullptr;
PFNGLCREATESHADERPROC p_glCreateShader = nullptr;
PFNGLDELETEBUFFERSPROC p_glDeleteBuffers = nullptr;
PFNGLDELETEPROGRAMPROC p_glDeleteProgram = nullptr;
PFNGLDELETESHADERPROC p_glDeleteShader = nullptr;
PFNGLDELETEVERTEXARRAYSPROC p_glDeleteVertexArrays = nullptr;
PFNGLENABLEVERTEXATTRIBARRAYPROC p_glEnableVertexAttribArray = nullptr;
PFNGLGENBUFFERSPROC p_glGenBuffers = nullptr;
PFNGLGENERATEMIPMAPPROC p_glGenerateMipmap = nullptr;
PFNGLGENVERTEXARRAYSPROC p_glGenVertexArrays = nullptr;
PFNGLGETPROGRAMINFOLOGPROC p_glGetProgramInfoLog = nullptr;
PFNGLGETPROGRAMIVPROC p_glGetProgramiv = nullptr;
PFNGLGETSHADERINFOLOGPROC p_glGetShaderInfoLog = nullptr;
PFNGLGETSHADERIVPROC p_glGetShaderiv = nullptr;
PFNGLGETUNIFORMLOCATIONPROC p_glGetUniformLocation = nullptr;
PFNGLLINKPROGRAMPROC p_glLinkProgram = nullptr;
PFNGLSHADERSOURCEPROC p_glShaderSource = nullptr;
PFNGLUNIFORM1FPROC p_glUniform1f = nullptr;
PFNGLUNIFORM1IPROC p_glUniform1i = nullptr;
PFNGLUNIFORM2FPROC p_glUniform2f = nullptr;
PFNGLUNIFORM3FPROC p_glUniform3f = nullptr;
PFNGLUNIFORM4FPROC p_glUniform4f = nullptr;
PFNGLUSEPROGRAMPROC p_glUseProgram = nullptr;
PFNGLVERTEXATTRIBPOINTERPROC p_glVertexAttribPointer = nullptr;

namespace {

template <typename Fn>
bool load_one(Fn& out, const char* name, std::string& err_out) {
    SDL_FunctionPointer fp = SDL_GL_GetProcAddress(name);
    if (!fp) {
        err_out = std::string("Missing OpenGL 3.3 function: ") + name;
        return false;
    }
    out = reinterpret_cast<Fn>(fp);
    return true;
}

} // namespace

bool load_gl_functions(std::string& err_out) {
    return load_one(p_glActiveTexture, "glActiveTexture", err_out) &&
           load_one(p_glAttachShader, "glAttachShader", err_out) &&
           load_one(p_glBindBuffer, "glBindBuffer", err_out) &&
           load_one(p_glBindVertexArray, "glBindVertexArray", err_out) &&
           load_one(p_glBufferData, "glBufferData", err_out) &&
           load_one(p_glBufferSubData, "glBufferSubData", err_out) &&
           load_one(p_glCompileShader, "glCompileShader", err_out) &&
           load_one(p_glCreateProgram, "glCreateProgram", err_out) &&
           load_one(p_glCreateShader, "glCreateShader", err_out) &&
           load_one(p_glDeleteBuffers, "glDeleteBuffers", err_out) &&
           load_one(p_glDeleteProgram, "glDeleteProgram", err_out) &&
           load_one(p_glDeleteShader, "glDeleteShader", err_out) &&
           load_one(p_glDeleteVertexArrays, "glDeleteVertexArrays", err_out) &&
           load_one(p_glEnableVertexAttribArray, "glEnableVertexAttribArray", err_out) &&
           load_one(p_glGenBuffers, "glGenBuffers", err_out) &&
           load_one(p_glGenerateMipmap, "glGenerateMipmap", err_out) &&
           load_one(p_glGenVertexArrays, "glGenVertexArrays", err_out) &&
           load_one(p_glGetProgramInfoLog, "glGetProgramInfoLog", err_out) &&
           load_one(p_glGetProgramiv, "glGetProgramiv", err_out) &&
           load_one(p_glGetShaderInfoLog, "glGetShaderInfoLog", err_out) &&
           load_one(p_glGetShaderiv, "glGetShaderiv", err_out) &&
           load_one(p_glGetUniformLocation, "glGetUniformLocation", err_out) &&
           load_one(p_glLinkProgram, "glLinkProgram", err_out) &&
           load_one(p_glShaderSource, "glShaderSource", err_out) &&
           load_one(p_glUniform1f, "glUniform1f", err_out) &&
           load_one(p_glUniform1i, "glUniform1i", err_out) &&
           load_one(p_glUniform2f, "glUniform2f", err_out) &&
           load_one(p_glUniform3f, "glUniform3f", err_out) &&
           load_one(p_glUniform4f, "glUniform4f", err_out) &&
           load_one(p_glUseProgram, "glUseProgram", err_out) &&
           load_one(p_glVertexAttribPointer, "glVertexAttribPointer", err_out);
}

} // namespace vn
