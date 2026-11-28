// gui/gl_loader.hpp
#pragma once

#include <GLFW/glfw3.h>
#include <cstddef>
#include <cstdint>

#ifndef APIENTRY
#ifdef _WIN32
#define APIENTRY __stdcall
#else
#define APIENTRY
#endif
#endif

#ifndef APIENTRYP
#define APIENTRYP APIENTRY *
#endif

// OpenGL 3.3 Core constants not present in legacy Windows gl.h (OpenGL 1.1)
#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER                   0x8892
#endif
#ifndef GL_STREAM_DRAW
#define GL_STREAM_DRAW                    0x88E0
#endif
#ifndef GL_STATIC_DRAW
#define GL_STATIC_DRAW                    0x88E4
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER                0x8B30
#endif
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER                  0x8B31
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS                 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS                    0x8B82
#endif
#ifndef GL_PROGRAM_POINT_SIZE
#define GL_PROGRAM_POINT_SIZE             0x8642
#endif

using GLchar = char;
using GLsizeiptr = std::ptrdiff_t;
using GLintptr = std::ptrdiff_t;

namespace nbody::gl {

using PFNGLCREATESHADERPROC = GLuint(APIENTRYP)(GLenum type);
using PFNGLSHADERSOURCEPROC = void(APIENTRYP)(GLuint shader, GLsizei count, const GLchar *const *string, const GLint *length);
using PFNGLCOMPILESHADERPROC = void(APIENTRYP)(GLuint shader);
using PFNGLGETSHADERIVPROC = void(APIENTRYP)(GLuint shader, GLenum pname, GLint *params);
using PFNGLGETSHADERINFOLOGPROC = void(APIENTRYP)(GLuint shader, GLsizei bufSize, GLsizei *length, GLchar *infoLog);
using PFNGLDELETESHADERPROC = void(APIENTRYP)(GLuint shader);

using PFNGLCREATEPROGRAMPROC = GLuint(APIENTRYP)(void);
using PFNGLATTACHSHADERPROC = void(APIENTRYP)(GLuint program, GLuint shader);
using PFNGLLINKPROGRAMPROC = void(APIENTRYP)(GLuint program);
using PFNGLGETPROGRAMIVPROC = void(APIENTRYP)(GLuint program, GLenum pname, GLint *params);
using PFNGLGETPROGRAMINFOLOGPROC = void(APIENTRYP)(GLuint program, GLsizei bufSize, GLsizei *length, GLchar *infoLog);
using PFNGLDELETEPROGRAMPROC = void(APIENTRYP)(GLuint program);
using PFNGLUSEPROGRAMPROC = void(APIENTRYP)(GLuint program);

using PFNGLGETUNIFORMLOCATIONPROC = GLint(APIENTRYP)(GLuint program, const GLchar *name);
using PFNGLUNIFORM1FPROC = void(APIENTRYP)(GLint location, GLfloat v0);
using PFNGLUNIFORM2FPROC = void(APIENTRYP)(GLint location, GLfloat v0, GLfloat v1);
using PFNGLUNIFORM4FPROC = void(APIENTRYP)(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3);

using PFNGLGENVERTEXARRAYSPROC = void(APIENTRYP)(GLsizei n, GLuint *arrays);
using PFNGLBINDVERTEXARRAYPROC = void(APIENTRYP)(GLuint array);
using PFNGLDELETEVERTEXARRAYSPROC = void(APIENTRYP)(GLsizei n, const GLuint *arrays);

using PFNGLGENBUFFERSPROC = void(APIENTRYP)(GLsizei n, GLuint *buffers);
using PFNGLBINDBUFFERPROC = void(APIENTRYP)(GLenum target, GLuint buffer);
using PFNGLBUFFERDATAPROC = void(APIENTRYP)(GLenum target, GLsizeiptr size, const void *data, GLenum usage);
using PFNGLBUFFERSUBDATAPROC = void(APIENTRYP)(GLenum target, GLintptr offset, GLsizeiptr size, const void *data);
using PFNGLDELETEBUFFERSPROC = void(APIENTRYP)(GLsizei n, const GLuint *buffers);

using PFNGLENABLEVERTEXATTRIBARRAYPROC = void(APIENTRYP)(GLuint index);
using PFNGLVERTEXATTRIBPOINTERPROC = void(APIENTRYP)(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void *pointer);

struct Functions {
    PFNGLCREATESHADERPROC CreateShader = nullptr;
    PFNGLSHADERSOURCEPROC ShaderSource = nullptr;
    PFNGLCOMPILESHADERPROC CompileShader = nullptr;
    PFNGLGETSHADERIVPROC GetShaderiv = nullptr;
    PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog = nullptr;
    PFNGLDELETESHADERPROC DeleteShader = nullptr;

    PFNGLCREATEPROGRAMPROC CreateProgram = nullptr;
    PFNGLATTACHSHADERPROC AttachShader = nullptr;
    PFNGLLINKPROGRAMPROC LinkProgram = nullptr;
    PFNGLGETPROGRAMIVPROC GetProgramiv = nullptr;
    PFNGLGETPROGRAMINFOLOGPROC GetProgramInfoLog = nullptr;
    PFNGLDELETEPROGRAMPROC DeleteProgram = nullptr;
    PFNGLUSEPROGRAMPROC UseProgram = nullptr;

    PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation = nullptr;
    PFNGLUNIFORM1FPROC Uniform1f = nullptr;
    PFNGLUNIFORM2FPROC Uniform2f = nullptr;
    PFNGLUNIFORM4FPROC Uniform4f = nullptr;

    PFNGLGENVERTEXARRAYSPROC GenVertexArrays = nullptr;
    PFNGLBINDVERTEXARRAYPROC BindVertexArray = nullptr;
    PFNGLDELETEVERTEXARRAYSPROC DeleteVertexArrays = nullptr;

    PFNGLGENBUFFERSPROC GenBuffers = nullptr;
    PFNGLBINDBUFFERPROC BindBuffer = nullptr;
    PFNGLBUFFERDATAPROC BufferData = nullptr;
    PFNGLBUFFERSUBDATAPROC BufferSubData = nullptr;
    PFNGLDELETEBUFFERSPROC DeleteBuffers = nullptr;

    PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray = nullptr;
    PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer = nullptr;

    bool load() {
        auto get = [](const char *name) { return glfwGetProcAddress(name); };

        CreateShader = reinterpret_cast<PFNGLCREATESHADERPROC>(get("glCreateShader"));
        ShaderSource = reinterpret_cast<PFNGLSHADERSOURCEPROC>(get("glShaderSource"));
        CompileShader = reinterpret_cast<PFNGLCOMPILESHADERPROC>(get("glCompileShader"));
        GetShaderiv = reinterpret_cast<PFNGLGETSHADERIVPROC>(get("glGetShaderiv"));
        GetShaderInfoLog = reinterpret_cast<PFNGLGETSHADERINFOLOGPROC>(get("glGetShaderInfoLog"));
        DeleteShader = reinterpret_cast<PFNGLDELETESHADERPROC>(get("glDeleteShader"));

        CreateProgram = reinterpret_cast<PFNGLCREATEPROGRAMPROC>(get("glCreateProgram"));
        AttachShader = reinterpret_cast<PFNGLATTACHSHADERPROC>(get("glAttachShader"));
        LinkProgram = reinterpret_cast<PFNGLLINKPROGRAMPROC>(get("glLinkProgram"));
        GetProgramiv = reinterpret_cast<PFNGLGETPROGRAMIVPROC>(get("glGetProgramiv"));
        GetProgramInfoLog = reinterpret_cast<PFNGLGETPROGRAMINFOLOGPROC>(get("glGetProgramInfoLog"));
        DeleteProgram = reinterpret_cast<PFNGLDELETEPROGRAMPROC>(get("glDeleteProgram"));
        UseProgram = reinterpret_cast<PFNGLUSEPROGRAMPROC>(get("glUseProgram"));

        GetUniformLocation = reinterpret_cast<PFNGLGETUNIFORMLOCATIONPROC>(get("glGetUniformLocation"));
        Uniform1f = reinterpret_cast<PFNGLUNIFORM1FPROC>(get("glUniform1f"));
        Uniform2f = reinterpret_cast<PFNGLUNIFORM2FPROC>(get("glUniform2f"));
        Uniform4f = reinterpret_cast<PFNGLUNIFORM4FPROC>(get("glUniform4f"));

        GenVertexArrays = reinterpret_cast<PFNGLGENVERTEXARRAYSPROC>(get("glGenVertexArrays"));
        BindVertexArray = reinterpret_cast<PFNGLBINDVERTEXARRAYPROC>(get("glBindVertexArray"));
        DeleteVertexArrays = reinterpret_cast<PFNGLDELETEVERTEXARRAYSPROC>(get("glDeleteVertexArrays"));

        GenBuffers = reinterpret_cast<PFNGLGENBUFFERSPROC>(get("glGenBuffers"));
        BindBuffer = reinterpret_cast<PFNGLBINDBUFFERPROC>(get("glBindBuffer"));
        BufferData = reinterpret_cast<PFNGLBUFFERDATAPROC>(get("glBufferData"));
        BufferSubData = reinterpret_cast<PFNGLBUFFERSUBDATAPROC>(get("glBufferSubData"));
        DeleteBuffers = reinterpret_cast<PFNGLDELETEBUFFERSPROC>(get("glDeleteBuffers"));

        EnableVertexAttribArray = reinterpret_cast<PFNGLENABLEVERTEXATTRIBARRAYPROC>(get("glEnableVertexAttribArray"));
        VertexAttribPointer = reinterpret_cast<PFNGLVERTEXATTRIBPOINTERPROC>(get("glVertexAttribPointer"));

        return CreateShader && ShaderSource && CompileShader && CreateProgram &&
               LinkProgram && UseProgram && GenVertexArrays && BindVertexArray &&
               GenBuffers && BindBuffer && BufferData && VertexAttribPointer;
    }
};

} // namespace nbody::gl
