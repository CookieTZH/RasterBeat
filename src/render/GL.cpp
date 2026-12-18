#include "render/GL.hpp"

#include <SDL3/SDL.h>

namespace rb::gl {

Functions fn{};

bool load(std::string* error) {
    const Functions zero{};
    fn = zero;

    bool ok = true;
    std::string missing;

    auto resolve = [&](const char* name) -> SDL_FunctionPointer {
        SDL_FunctionPointer p = SDL_GL_GetProcAddress(name);
        if (!p) {
            ok = false;
            if (!missing.empty()) missing += ", ";
            missing += name;
        }
        return p;
    };

#define RB_LOAD(field, name) fn.field = reinterpret_cast<decltype(fn.field)>(resolve(name))
    RB_LOAD(GetString, "glGetString");
    RB_LOAD(GetIntegerv, "glGetIntegerv");
    RB_LOAD(GetError, "glGetError");
    RB_LOAD(Viewport, "glViewport");
    RB_LOAD(Scissor, "glScissor");
    RB_LOAD(Enable, "glEnable");
    RB_LOAD(Disable, "glDisable");
    RB_LOAD(BlendFunc, "glBlendFunc");
    RB_LOAD(ClearColor, "glClearColor");
    RB_LOAD(Clear, "glClear");
    RB_LOAD(Finish, "glFinish");
    RB_LOAD(PixelStorei, "glPixelStorei");
    RB_LOAD(ReadPixels, "glReadPixels");
    RB_LOAD(GetTexImage, "glGetTexImage");
    RB_LOAD(CreateShader, "glCreateShader");
    RB_LOAD(ShaderSource, "glShaderSource");
    RB_LOAD(CompileShader, "glCompileShader");
    RB_LOAD(GetShaderiv, "glGetShaderiv");
    RB_LOAD(GetShaderInfoLog, "glGetShaderInfoLog");
    RB_LOAD(DeleteShader, "glDeleteShader");
    RB_LOAD(CreateProgram, "glCreateProgram");
    RB_LOAD(AttachShader, "glAttachShader");
    RB_LOAD(LinkProgram, "glLinkProgram");
    RB_LOAD(GetProgramiv, "glGetProgramiv");
    RB_LOAD(GetProgramInfoLog, "glGetProgramInfoLog");
    RB_LOAD(DeleteProgram, "glDeleteProgram");
    RB_LOAD(UseProgram, "glUseProgram");
    RB_LOAD(GetUniformLocation, "glGetUniformLocation");
    RB_LOAD(Uniform1i, "glUniform1i");
    RB_LOAD(Uniform3fv, "glUniform3fv");
    RB_LOAD(Uniform4f, "glUniform4f");
    RB_LOAD(GenVertexArrays, "glGenVertexArrays");
    RB_LOAD(BindVertexArray, "glBindVertexArray");
    RB_LOAD(DeleteVertexArrays, "glDeleteVertexArrays");
    RB_LOAD(GenBuffers, "glGenBuffers");
    RB_LOAD(BindBuffer, "glBindBuffer");
    RB_LOAD(BufferData, "glBufferData");
    RB_LOAD(DeleteBuffers, "glDeleteBuffers");
    RB_LOAD(EnableVertexAttribArray, "glEnableVertexAttribArray");
    RB_LOAD(VertexAttribPointer, "glVertexAttribPointer");
    RB_LOAD(DrawArrays, "glDrawArrays");
    RB_LOAD(GenTextures, "glGenTextures");
    RB_LOAD(BindTexture, "glBindTexture");
    RB_LOAD(ActiveTexture, "glActiveTexture");
    RB_LOAD(TexImage2D, "glTexImage2D");
    RB_LOAD(TexSubImage2D, "glTexSubImage2D");
    RB_LOAD(TexParameteri, "glTexParameteri");
    RB_LOAD(DeleteTextures, "glDeleteTextures");
#undef RB_LOAD

    if (!ok) {
        fn = zero;
        if (error) *error = "OpenGL 3.3 entry points could not be resolved (missing: " + missing + ")";
        return false;
    }
    return true;
}

void unload() {
    const Functions zero{};
    fn = zero;
}

} // namespace rb::gl
