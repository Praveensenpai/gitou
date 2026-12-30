#pragma once

#include <SDL3/SDL_opengl.h>

#include <string>

namespace vn {

bool load_gl_functions(std::string& err_out);

extern PFNGLACTIVETEXTUREPROC p_glActiveTexture;
extern PFNGLATTACHSHADERPROC p_glAttachShader;
extern PFNGLBINDBUFFERPROC p_glBindBuffer;
extern PFNGLBINDVERTEXARRAYPROC p_glBindVertexArray;
extern PFNGLBUFFERDATAPROC p_glBufferData;
extern PFNGLBUFFERSUBDATAPROC p_glBufferSubData;
extern PFNGLCOMPILESHADERPROC p_glCompileShader;
extern PFNGLCREATEPROGRAMPROC p_glCreateProgram;
extern PFNGLCREATESHADERPROC p_glCreateShader;
extern PFNGLDELETEBUFFERSPROC p_glDeleteBuffers;
extern PFNGLDELETEPROGRAMPROC p_glDeleteProgram;
extern PFNGLDELETESHADERPROC p_glDeleteShader;
extern PFNGLDELETEVERTEXARRAYSPROC p_glDeleteVertexArrays;
extern PFNGLENABLEVERTEXATTRIBARRAYPROC p_glEnableVertexAttribArray;
extern PFNGLGENBUFFERSPROC p_glGenBuffers;
extern PFNGLGENERATEMIPMAPPROC p_glGenerateMipmap;
extern PFNGLGENVERTEXARRAYSPROC p_glGenVertexArrays;
extern PFNGLGETPROGRAMINFOLOGPROC p_glGetProgramInfoLog;
extern PFNGLGETPROGRAMIVPROC p_glGetProgramiv;
extern PFNGLGETSHADERINFOLOGPROC p_glGetShaderInfoLog;
extern PFNGLGETSHADERIVPROC p_glGetShaderiv;
extern PFNGLGETUNIFORMLOCATIONPROC p_glGetUniformLocation;
extern PFNGLLINKPROGRAMPROC p_glLinkProgram;
extern PFNGLSHADERSOURCEPROC p_glShaderSource;
extern PFNGLUNIFORM1FPROC p_glUniform1f;
extern PFNGLUNIFORM1IPROC p_glUniform1i;
extern PFNGLUNIFORM2FPROC p_glUniform2f;
extern PFNGLUNIFORM3FPROC p_glUniform3f;
extern PFNGLUNIFORM4FPROC p_glUniform4f;
extern PFNGLUSEPROGRAMPROC p_glUseProgram;
extern PFNGLVERTEXATTRIBPOINTERPROC p_glVertexAttribPointer;

} // namespace vn

#define glActiveTexture vn::p_glActiveTexture
#define glAttachShader vn::p_glAttachShader
#define glBindBuffer vn::p_glBindBuffer
#define glBindVertexArray vn::p_glBindVertexArray
#define glBufferData vn::p_glBufferData
#define glBufferSubData vn::p_glBufferSubData
#define glCompileShader vn::p_glCompileShader
#define glCreateProgram vn::p_glCreateProgram
#define glCreateShader vn::p_glCreateShader
#define glDeleteBuffers vn::p_glDeleteBuffers
#define glDeleteProgram vn::p_glDeleteProgram
#define glDeleteShader vn::p_glDeleteShader
#define glDeleteVertexArrays vn::p_glDeleteVertexArrays
#define glEnableVertexAttribArray vn::p_glEnableVertexAttribArray
#define glGenBuffers vn::p_glGenBuffers
#define glGenerateMipmap vn::p_glGenerateMipmap
#define glGenVertexArrays vn::p_glGenVertexArrays
#define glGetProgramInfoLog vn::p_glGetProgramInfoLog
#define glGetProgramiv vn::p_glGetProgramiv
#define glGetShaderInfoLog vn::p_glGetShaderInfoLog
#define glGetShaderiv vn::p_glGetShaderiv
#define glGetUniformLocation vn::p_glGetUniformLocation
#define glLinkProgram vn::p_glLinkProgram
#define glShaderSource vn::p_glShaderSource
#define glUniform1f vn::p_glUniform1f
#define glUniform1i vn::p_glUniform1i
#define glUniform2f vn::p_glUniform2f
#define glUniform3f vn::p_glUniform3f
#define glUniform4f vn::p_glUniform4f
#define glUseProgram vn::p_glUseProgram
#define glVertexAttribPointer vn::p_glVertexAttribPointer
