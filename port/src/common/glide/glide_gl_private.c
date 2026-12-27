/* The program's OpenGL context: private, showing nothing, one a card; the thread's own context is put
 * back after every use.  macOS: CGL.  Another system answers the same four calls (WGL, EGL). */
#include "common/glide/glide_gl_host.h"
#include <OpenGL/OpenGL.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct { CGLContextObj cgl; os_gl gl; } private_context;
static os_gl_function find(const char *name) { return (os_gl_function)dlsym(RTLD_DEFAULT, name); }
void *os_gl_open(char *error, size_t capacity)
{
    const CGLPixelFormatAttribute attrs[] = { kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core,
                                              kCGLPFAAccelerated, (CGLPixelFormatAttribute)0 };
    CGLPixelFormatObj format = NULL;
    GLint found = 0;
    const char *missing = "";
    private_context *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    CGLError e = CGLChoosePixelFormat(attrs, &format, &found);
    if (e == kCGLNoError && format) e = CGLCreateContext(format, NULL, &c->cgl);
    if (format) CGLDestroyPixelFormat(format);
    if (e != kCGLNoError || !c->cgl) { if (error && capacity) snprintf(error, capacity, "CGL: %s", CGLErrorString(e)); }
    else if (!os_gl_load(&c->gl, find, &missing)) { if (error && capacity) snprintf(error, capacity, "OpenGL has no %s", missing); }
    else return c;
    os_gl_close(c);
    return NULL;
}
void os_gl_close(void *context)
{
    private_context *c = context;
    if (c->cgl) CGLDestroyContext(c->cgl);
    free(c);
}
const os_gl *os_gl_take(void *context, void **before)
{
    private_context *c = context;
    *before = CGLGetCurrentContext();
    return CGLSetCurrentContext(c->cgl) == kCGLNoError ? &c->gl : NULL;
}
int os_gl_give(void *context, void *before) { (void)context; return CGLSetCurrentContext(before) == kCGLNoError ? 0 : -1; }
