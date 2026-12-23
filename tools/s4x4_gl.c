/* Fixed-function GL imports of the GOG OpenGL executable. The POD guest arena
 * is stable, including client arrays retained between pointer setup and draw. */
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl.h>
#include <OpenGL/glu.h>
#include <string.h>
#include "win32hle.h"

static GLfloat float_arg(int index)
{
    uint32_t bits = A32(index);
    GLfloat value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static GLdouble double_arg(int index)
{
    GLdouble value;
    memcpy(&value, hle_ptr(g_esp + 4 + 4 * index), sizeof value);
    return value;
}

/* Each count is the number of x86 stack words, including both halves of a
 * double. Integer-to-float conversion would corrupt colours and projection. */
#define FORWARD(name, words, ...) \
    static void guest_##name(void) { name(__VA_ARGS__); RETV(words); }

FORWARD(glEnable, 1, A32(0))
FORWARD(glDisable, 1, A32(0))
FORWARD(glDepthMask, 1, A32(0))
FORWARD(glDepthFunc, 1, A32(0))
FORWARD(glDepthRange, 4, double_arg(0), double_arg(2))
FORWARD(glClearDepth, 2, double_arg(0))
FORWARD(glClear, 1, A32(0))
FORWARD(glClearColor, 4, float_arg(0), float_arg(1), float_arg(2), float_arg(3))
FORWARD(glMatrixMode, 1, A32(0))
FORWARD(glLoadIdentity, 0)
FORWARD(glPushMatrix, 0)
FORWARD(glPopMatrix, 0)
FORWARD(glFrustum, 12, double_arg(0), double_arg(2), double_arg(4), double_arg(6), double_arg(8), double_arg(10))
FORWARD(glScalef, 3, float_arg(0), float_arg(1), float_arg(2))
FORWARD(glViewport, 4, A32(0), A32(1), A32(2), A32(3))
FORWARD(glFrontFace, 1, A32(0))
FORWARD(glShadeModel, 1, A32(0))
FORWARD(glHint, 2, A32(0), A32(1))
FORWARD(glAlphaFunc, 2, A32(0), float_arg(1))
FORWARD(glBlendFunc, 2, A32(0), A32(1))
FORWARD(glFogi, 2, A32(0), A32(1))
FORWARD(glFogf, 2, A32(0), float_arg(1))
FORWARD(glFogfv, 2, A32(0), APTR(1))
FORWARD(glLineWidth, 1, float_arg(0))
FORWARD(glVertexPointer, 4, A32(0), A32(1), A32(2), APTR(3))
FORWARD(glTexCoordPointer, 4, A32(0), A32(1), A32(2), APTR(3))
FORWARD(glColorPointer, 4, A32(0), A32(1), A32(2), APTR(3))
FORWARD(glEnableClientState, 1, A32(0))
FORWARD(glDisableClientState, 1, A32(0))
FORWARD(glDrawArrays, 3, A32(0), A32(1), A32(2))
FORWARD(glDrawPixels, 5, A32(0), A32(1), A32(2), A32(3), APTR(4))
FORWARD(glReadPixels, 7, A32(0), A32(1), A32(2), A32(3), A32(4), A32(5), APTR(6))
FORWARD(glBindTexture, 2, A32(0), A32(1))
FORWARD(glGenTextures, 2, A32(0), APTR(1))
FORWARD(glDeleteTextures, 2, A32(0), APTR(1))
FORWARD(glGetTexLevelParameteriv, 4, A32(0), A32(1), A32(2), APTR(3))
FORWARD(glTexImage2D, 9, A32(0), A32(1), A32(2), A32(3), A32(4), A32(5), A32(6), A32(7), APTR(8))
FORWARD(glTexEnvf, 3, A32(0), A32(1), float_arg(2))
FORWARD(glTexParameterf, 3, A32(0), A32(1), float_arg(2))
FORWARD(glGetIntegerv, 2, A32(0), APTR(1))
FORWARD(glFinish, 0)
FORWARD(glFlush, 0)

static void guest_glGetError(void) { RET(glGetError(), 0); }
static void guest_gluBuild2DMipmaps(void)
{
    GLint status = gluBuild2DMipmaps(A32(0), A32(1), A32(2), A32(3), A32(4), A32(5), APTR(6));
    RET(status, 7);
}

#define SHIM(name) {#name, guest_##name}
const win32hle_shim s4x4_gl_shims[] = {
    SHIM(glEnable), SHIM(glDisable), SHIM(glDepthMask), SHIM(glDepthFunc), SHIM(glDepthRange),
    SHIM(glClearDepth), SHIM(glClear), SHIM(glClearColor), SHIM(glMatrixMode), SHIM(glLoadIdentity),
    SHIM(glPushMatrix), SHIM(glPopMatrix), SHIM(glFrustum), SHIM(glScalef), SHIM(glViewport),
    SHIM(glFrontFace), SHIM(glShadeModel), SHIM(glHint), SHIM(glAlphaFunc), SHIM(glBlendFunc),
    SHIM(glFogi), SHIM(glFogf), SHIM(glFogfv), SHIM(glLineWidth), SHIM(glVertexPointer),
    SHIM(glTexCoordPointer), SHIM(glColorPointer), SHIM(glEnableClientState),
    SHIM(glDisableClientState), SHIM(glDrawArrays), SHIM(glDrawPixels), SHIM(glReadPixels),
    SHIM(glBindTexture), SHIM(glGenTextures), SHIM(glDeleteTextures), SHIM(glGetTexLevelParameteriv),
    SHIM(glTexImage2D), SHIM(glTexEnvf), SHIM(glTexParameterf), SHIM(glGetIntegerv), SHIM(glFinish),
    SHIM(glFlush), SHIM(glGetError), SHIM(gluBuild2DMipmaps), {NULL, NULL}
};
