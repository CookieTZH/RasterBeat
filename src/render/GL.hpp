#pragma once

// Minimal internal OpenGL 3.3 Core loader for RasterBeat.
// No GLEW/GLAD: every entry point is resolved at runtime through
// SDL_GL_GetProcAddress(). This header is internal to src/render.

#include <cstddef>
#include <cstdint>
#include <string>

#define RB_GLAPI __stdcall

namespace rb::gl {

using GLenum = unsigned int;
using GLboolean = unsigned char;
using GLbitfield = unsigned int;
using GLint = int;
using GLsizei = int;
using GLuint = unsigned int;
using GLfloat = float;
using GLchar = char;
using GLubyte = unsigned char;
using GLintptr = std::intptr_t;
using GLsizeiptr = std::ptrdiff_t;

inline constexpr GLenum GL_FALSE = 0;
inline constexpr GLenum GL_TRUE = 1;
inline constexpr GLenum GL_NO_ERROR = 0;
inline constexpr GLenum GL_TRIANGLES = 0x0004;
inline constexpr GLenum GL_FLOAT = 0x1406;
inline constexpr GLenum GL_UNSIGNED_BYTE = 0x1401;
inline constexpr GLenum GL_UNSIGNED_SHORT = 0x1403;
inline constexpr GLenum GL_UNSIGNED_INT = 0x1405;
inline constexpr GLenum GL_COLOR_BUFFER_BIT = 0x00004000;
inline constexpr GLenum GL_DEPTH_TEST = 0x0B71;
inline constexpr GLenum GL_CULL_FACE = 0x0B44;
inline constexpr GLenum GL_BLEND = 0x0BE2;
inline constexpr GLenum GL_SCISSOR_TEST = 0x0C11;
inline constexpr GLenum GL_PACK_ALIGNMENT = 0x0D05;
inline constexpr GLenum GL_UNPACK_ALIGNMENT = 0x0CF5;
inline constexpr GLenum GL_TEXTURE_2D = 0x0DE1;
inline constexpr GLenum GL_SRC_ALPHA = 0x0302;
inline constexpr GLenum GL_ONE_MINUS_SRC_ALPHA = 0x0303;
inline constexpr GLenum GL_ONE = 1;
inline constexpr GLenum GL_TEXTURE_MAG_FILTER = 0x2800;
inline constexpr GLenum GL_TEXTURE_MIN_FILTER = 0x2801;
inline constexpr GLenum GL_TEXTURE_WRAP_S = 0x2802;
inline constexpr GLenum GL_TEXTURE_WRAP_T = 0x2803;
inline constexpr GLenum GL_LINEAR = 0x2601;
inline constexpr GLenum GL_NEAREST = 0x2600;
inline constexpr GLenum GL_CLAMP_TO_EDGE = 0x812F;
inline constexpr GLenum GL_RGBA = 0x1908;
inline constexpr GLenum GL_RGBA8 = 0x8058;
inline constexpr GLenum GL_ARRAY_BUFFER = 0x8892;
inline constexpr GLenum GL_STREAM_DRAW = 0x88E0;
inline constexpr GLenum GL_DYNAMIC_DRAW = 0x88E8;
inline constexpr GLenum GL_FRAGMENT_SHADER = 0x8B30;
inline constexpr GLenum GL_VERTEX_SHADER = 0x8B31;
inline constexpr GLenum GL_COMPILE_STATUS = 0x8B81;
inline constexpr GLenum GL_LINK_STATUS = 0x8B82;
inline constexpr GLenum GL_INFO_LOG_LENGTH = 0x8B84;
inline constexpr GLenum GL_TEXTURE0 = 0x84C0;
inline constexpr GLenum GL_VERSION = 0x1F02;
inline constexpr GLenum GL_VENDOR = 0x1F00;
inline constexpr GLenum GL_RENDERER = 0x1F01;
inline constexpr GLenum GL_SHADING_LANGUAGE_VERSION = 0x8B8C;
inline constexpr GLenum GL_MAX_TEXTURE_SIZE = 0x0D33;
inline constexpr GLenum GL_VIEWPORT = 0x0BA2;
inline constexpr GLenum GL_SCISSOR_BOX = 0x0C10;

struct Functions {
    const GLubyte* (RB_GLAPI* GetString)(GLenum);
    void (RB_GLAPI* GetIntegerv)(GLenum, GLint*);
    GLenum (RB_GLAPI* GetError)();
    void (RB_GLAPI* Viewport)(GLint, GLint, GLsizei, GLsizei);
    void (RB_GLAPI* Scissor)(GLint, GLint, GLsizei, GLsizei);
    void (RB_GLAPI* Enable)(GLenum);
    void (RB_GLAPI* Disable)(GLenum);
    void (RB_GLAPI* BlendFunc)(GLenum, GLenum);
    void (RB_GLAPI* ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
    void (RB_GLAPI* Clear)(GLbitfield);
    void (RB_GLAPI* Finish)();
    void (RB_GLAPI* PixelStorei)(GLenum, GLint);
    void (RB_GLAPI* ReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
    void (RB_GLAPI* GetTexImage)(GLenum, GLint, GLenum, GLenum, void*);

    GLuint (RB_GLAPI* CreateShader)(GLenum);
    void (RB_GLAPI* ShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*);
    void (RB_GLAPI* CompileShader)(GLuint);
    void (RB_GLAPI* GetShaderiv)(GLuint, GLenum, GLint*);
    void (RB_GLAPI* GetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
    void (RB_GLAPI* DeleteShader)(GLuint);

    GLuint (RB_GLAPI* CreateProgram)();
    void (RB_GLAPI* AttachShader)(GLuint, GLuint);
    void (RB_GLAPI* LinkProgram)(GLuint);
    void (RB_GLAPI* GetProgramiv)(GLuint, GLenum, GLint*);
    void (RB_GLAPI* GetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
    void (RB_GLAPI* DeleteProgram)(GLuint);
    void (RB_GLAPI* UseProgram)(GLuint);
    GLint (RB_GLAPI* GetUniformLocation)(GLuint, const GLchar*);
    void (RB_GLAPI* Uniform1i)(GLint, GLint);
    void (RB_GLAPI* Uniform3fv)(GLint, GLsizei, const GLfloat*);
    void (RB_GLAPI* Uniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);

    void (RB_GLAPI* GenVertexArrays)(GLsizei, GLuint*);
    void (RB_GLAPI* BindVertexArray)(GLuint);
    void (RB_GLAPI* DeleteVertexArrays)(GLsizei, const GLuint*);
    void (RB_GLAPI* GenBuffers)(GLsizei, GLuint*);
    void (RB_GLAPI* BindBuffer)(GLenum, GLuint);
    void (RB_GLAPI* BufferData)(GLenum, GLsizeiptr, const void*, GLenum);
    void (RB_GLAPI* DeleteBuffers)(GLsizei, const GLuint*);
    void (RB_GLAPI* EnableVertexAttribArray)(GLuint);
    void (RB_GLAPI* VertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
    void (RB_GLAPI* DrawArrays)(GLenum, GLint, GLsizei);

    void (RB_GLAPI* GenTextures)(GLsizei, GLuint*);
    void (RB_GLAPI* BindTexture)(GLenum, GLuint);
    void (RB_GLAPI* ActiveTexture)(GLenum);
    void (RB_GLAPI* TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
    void (RB_GLAPI* TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*);
    void (RB_GLAPI* TexParameteri)(GLenum, GLenum, GLint);
    void (RB_GLAPI* DeleteTextures)(GLsizei, const GLuint*);
};

extern Functions fn;

// Resolves all entry points. Returns false and fills *error when a required
// symbol cannot be found (e.g. no current GL context / plain GDI OpenGL 1.1).
bool load(std::string* error = nullptr);

// Zeroes the function table. Texture destructors become no-ops afterwards.
void unload();

} // namespace rb::gl
