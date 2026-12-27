#pragma once
/* What the OpenGL drawing (glide_opengl.c) asks of its host: a context of OpenGL 4.1 core and that
 * context's functions, by name.  The program has a private one that shows nothing
 * (glide_gl_private.c), the Libretro core the frontend's (host/libretro/gl.c).  The drawing itself
 * is one file for both: it draws into buffers of its own, reads them back, and leaves the context
 * at OpenGL's defaults after every use, since it may not be its alone. */
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#include <OpenGL/gl3ext.h>
#include <stddef.h>
#define OS_GL_FUNCTIONS(X) \
    X(ActiveTexture) X(AttachShader) X(BindAttribLocation) X(BindBuffer) X(BindFragDataLocation) X(BindFramebuffer) \
    X(BindRenderbuffer) X(BindSampler) X(BindTexture) X(BindVertexArray) X(BlendEquation) X(BlendFuncSeparate) \
    X(BlitFramebuffer) X(BufferData) X(CheckFramebufferStatus) X(Clear) X(ClearColor) X(ClearDepth) X(ClearStencil) \
    X(ColorMask) X(CompileShader) X(CopyTexSubImage2D) X(CreateProgram) X(CreateShader) X(DeleteBuffers) \
    X(DeleteFramebuffers) X(DeleteProgram) X(DeleteRenderbuffers) X(DeleteShader) X(DeleteTextures) \
    X(DeleteVertexArrays) X(DepthFunc) X(DepthMask) X(Disable) X(DrawArrays) X(Enable) X(EnableVertexAttribArray) \
    X(FramebufferRenderbuffer) X(FramebufferTexture2D) X(GenBuffers) X(GenFramebuffers) X(GenRenderbuffers) \
    X(GenTextures) X(GenVertexArrays) X(GetError) X(GetIntegerv) X(GetProgramInfoLog) X(GetProgramiv) \
    X(GetShaderInfoLog) X(GetShaderiv) X(GetString) X(GetStringi) X(GetUniformLocation) X(LinkProgram) X(PixelStorei) \
    X(ReadPixels) X(RenderbufferStorage) X(Scissor) X(ShaderSource) X(StencilFunc) X(StencilMask) X(StencilOp) \
    X(TexImage2D) X(TexParameteri) X(TexSubImage2D) X(Uniform1fv) X(Uniform1i) X(Uniform1uiv) X(UseProgram) \
    X(VertexAttribPointer) X(Viewport)
typedef struct {
#define X(name) __typeof__(gl##name) *name;
    OS_GL_FUNCTIONS(X)
#undef X
    __typeof__(glTextureBarrierNV) *TextureBarrierNV;       /* NULL: the extension is not there */
} os_gl;
typedef void (*os_gl_function)(void);
/* every function found by its name; 0: one is missing, and `missing` is its name */
int os_gl_load(os_gl *to, os_gl_function (*find)(const char *name), const char **missing);
/* the host's: a context for one card, NULL: there is none, and `error` says why ... */
void *os_gl_open(char *error, size_t capacity);
void os_gl_close(void *context);
/* ... taken for use, NULL: it cannot be; and given back: 0 done */
const os_gl *os_gl_take(void *context, void **before);
int os_gl_give(void *context, void *before);
