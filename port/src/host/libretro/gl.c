/*
 * gl.c - the frontend's OpenGL context, for 3Dfx drawn by OpenGL (common/glide/glide_opengl.c).
 *
 * It is asked for as a game is loaded, the one moment the API has for it, and only where 3Dfx is to be
 * drawn by OpenGL.  From then on every picture of that load goes to the frontend through it, whoever
 * drew it: the engines read the card's picture back and draw over it, as in the program, and the
 * finished picture is copied into the frontend's buffer here.
 *
 * THE CONTEXT COMES AND GOES: the frontend makes it after the load, and may take it and give another at
 * any time (a change to the full screen).  What was drawn in it goes with it (glide_context_lost); the next
 * picture makes it anew.
 *
 * ONE COPY HAS IT.  RetroArch's run-ahead loads a second copy of the core's file beside the first (Second
 * Instance) and shows that one's pictures, but the context is the first one's: 1.22.2 refuses the copy one,
 * 1.21 says yes, forgets the first one's and never makes the copy's.  So a copy loaded beside one that has the
 * context refuses its game, and RetroArch runs ahead with the first alone; beside one without the context it
 * does not ask.  The copies share nothing but the process: the first one tells in its environment.
 *
 * The frontend's and the game's share one context: each use leaves it at OpenGL's defaults.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "core.h"
#include "common/glide/glide_gl_host.h"
#include "common/picture.h"
#include "common/raster.h"

struct core_gl {                            /* (kept memory: core.h) */
    struct retro_hw_render_callback asked;
    int    ready;                           /* the context is there, and has all that is needed ... */
    int    failed;                          /* ... or has not */
    char   why[200];                        /* not ready: why */
    os_gl  gl;
    GLuint texture, buffer;                 /* the finished picture, and a frame buffer to copy it from */
    int    width, height;
};

static void RETRO_CALLCONV context_gone(void)
{
    struct core_gl *g = core_get()->gl;
    if (!g) return;
    glide_context_lost();
    if (g->ready && g->texture) { g->gl.DeleteFramebuffers(1, &g->buffer); g->gl.DeleteTextures(1, &g->texture); }
    g->ready = 0;
    g->texture = g->buffer = 0;
}

static void RETRO_CALLCONV context_made(void)
{
    struct core_gl *g = core_get()->gl;
    const char *missing = "";
    GLint major = 0, minor = 0;
    if (!g) return;
    g->ready = 0;                           /* (one that was there is gone, if nothing was said of it) */
    g->texture = g->buffer = 0;
    glide_context_lost();
    if (!os_gl_load(&g->gl, (os_gl_function (*)(const char *))g->asked.get_proc_address, &missing)) {
        snprintf(g->why, sizeof g->why, "the frontend's OpenGL has no %s", missing);
    } else {
        g->gl.GetIntegerv(GL_MAJOR_VERSION, &major);
        g->gl.GetIntegerv(GL_MINOR_VERSION, &minor);
        if (major * 10 + minor < 41) snprintf(g->why, sizeof g->why, "OpenGL 4.1 is needed, the frontend's is %d.%d", major, minor);
        else g->ready = 1;
    }
    g->failed = !g->ready;
    if (g->ready) core_log(RETRO_LOG_INFO, "the frontend's OpenGL %d.%d, %s\n", major, minor, (const char *)g->gl.GetString(GL_RENDERER));
    else core_log(RETRO_LOG_ERROR, "%s\n", g->why);
}

int core_gl_ask(core *c)
{
    struct core_gl *g = (calloc)(1, sizeof *g);
    if (!g) return 0;
    snprintf(g->why, sizeof g->why, "the frontend has not made its OpenGL context");
    g->asked.context_type = RETRO_HW_CONTEXT_OPENGL_CORE;
    g->asked.version_major = 4;
    g->asked.version_minor = 1;
    g->asked.context_reset = context_made;
    g->asked.context_destroy = context_gone;
    g->asked.bottom_left_origin = false;    /* (the picture's first row is its top one) */
    c->gl = g;
    if (c->env(RETRO_ENVIRONMENT_SET_HW_RENDER, &g->asked)) return 1;
    core_gl_end(c);
    return 0;
}

void core_gl_end(core *c)
{
    (free)(c->gl);
    c->gl = NULL;
}

/* The frontend is told that its context is not wanted, and makes its video anew: from then on
   the pictures go as memory. */
int core_gl_failed(core *c)
{
    if (!c->gl || !c->gl->failed) return 0;
    core_gl_end(c);
    core_context_back(c);
    return 1;
}
void core_context_back(core *c)
{
    struct retro_hw_render_callback none = { .context_type = RETRO_HW_CONTEXT_NONE };
    struct retro_system_av_info info;
    if (c->marked) core_mark(c, 1);
    c->env(RETRO_ENVIRONMENT_SET_HW_RENDER, &none);
    retro_get_system_av_info(&info);
    c->env(RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO, &info);
}

/* The process's own environment, not the game's (port.h): (setenv).  With the process's number, since
   a program begun by this one is given the environment too. */
#define MARK "OPENSCREAMER_CORE_LOADED"
void core_mark(core *c, int loaded)
{
    char text[40];
    if (loaded) {
        snprintf(text, sizeof text, "%ld %s", (long)getpid(), c->gl || c->vk ? "context" : "plain");
        (setenv)(MARK, text, 1);
    } else if (c->marked) (unsetenv)(MARK);
    c->marked = loaded;
}
int core_first(void)
{
    const char *text = (getenv)(MARK);
    long process = 0;
    char what[8] = "";
    if (!text || sscanf(text, "%ld %7s", &process, what) != 2 || process != (long)getpid()) return 0;
    return !strcmp(what, "context") ? CORE_FIRST_CONTEXT : CORE_FIRST_PLAIN;
}

/* c->rgb in the frontend's buffer; 0: there is no context to do it in */
int core_gl_show(core *c)
{
    struct core_gl *g = c->gl;
    if (!g->ready || !c->rgb) return 0;
    const os_gl *gl = &g->gl;
    const int w = c->width, h = c->height, made = g->texture != 0;
    for (int i = 0; i < w * h; i++) c->rgb[i] |= 0xff000000u;
    if (!made) { gl->GenTextures(1, &g->texture); gl->GenFramebuffers(1, &g->buffer); }
    gl->ActiveTexture(GL_TEXTURE0);
    gl->BindTexture(GL_TEXTURE_2D, g->texture);
    gl->BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    gl->PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    if (!made || g->width != w || g->height != h) {
        gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        gl->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, c->rgb);
        g->width = w; g->height = h;
    } else gl->TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, c->rgb);
    gl->BindTexture(GL_TEXTURE_2D, 0);
    gl->BindFramebuffer(GL_READ_FRAMEBUFFER, g->buffer);
    gl->FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g->texture, 0);
    gl->BindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)g->asked.get_current_framebuffer());
    gl->Disable(GL_SCISSOR_TEST);
    gl->Disable(GL_FRAMEBUFFER_SRGB);
    gl->BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl->BindFramebuffer(GL_FRAMEBUFFER, 0);
    return 1;
}

/* ---- what the drawing asks of its host (glide_gl_host.h): the one context for every card ---- */

void *os_gl_open(char *error, size_t capacity)
{
    struct core_gl *g = core_get()->gl;
    if (g && g->ready) return g;
    if (error && capacity) snprintf(error, capacity, "%s", g ? g->why : "no OpenGL context was asked for");
    return NULL;
}
void os_gl_close(void *context) { (void)context; }
const os_gl *os_gl_take(void *context, void **before)
{
    struct core_gl *g = core_get()->gl;     /* (a card may outlive the context it was opened in) */
    *before = NULL;
    return g && g == context && g->ready ? &g->gl : NULL;
}
int os_gl_give(void *context, void *before) { (void)context; (void)before; return 0; }
