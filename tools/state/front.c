/*
 * front.c - a Libretro frontend of a few lines for the checks of the core, for what RetroArch
 * cannot be asked from a script: every picture's and every call's sound's check sum, keys and
 * buttons pressed at chosen pictures, states kept and loaded at chosen pictures, the stack the
 * core uses, the memory after each start and stop, the core loaded twice.  tools/state_check.py
 * builds and uses it.  macOS and Linux.
 *
 *   front CORE --system DIR --save DIR [--frames N] [--keys "F:KEY[:HOLD],..."] [--pad "F-T:ID,..."]
 *         [--shots "F,F,..."] [--out DIR] [--wav FILE] [--sums FILE] [--cycles N] [--reopen N]
 *         [--stack MB] [--pace]
 *
 *   --keys    at picture F the key goes down, HOLD pictures later (2 if not given) up.  KEY is a
 *             Libretro number or enter, esc, up, down, left, right, space, f1..f12, a letter
 *   --pad     from picture F to T the first controller's button ID (a RetroPad number) is held;
 *             F-T:ID:PORT another port's, F-T:ID:PORT:VALUE an analog trigger's (12, 13) or a
 *             stick's (100 left x, 101 left y, 102 right x, 103 right y)
 *   --systems "D,D,..."  the System directory of each cycle in turn; a load that fails is told and passed over
 *   --cycles  load, run, unload, that many times in the one process (1)
 *   --shot-cycle  the cycle whose pictures --shots keeps (1)
 *   --fresh   before every load but the first, empty what the core wrote in <save>/openscreamer
 *   --reopen  ... and the whole of it again with the library closed and opened (1)
 *   --stack   everything runs on a thread whose stack is this big and painted: its use is printed
 *   --pace    sleep to the core's pictures a second (without it: as fast as the computer, a fast forward)
 *   --content FILE   what is loaded (without it: nothing, the core's start without content)
 *   --opt "KEY=VALUE,..."       Core Options as the core finds them at the start (else its defaults)
 *   --opt-at "F:KEY=VALUE,..."  ... changed before picture F
 *   --reset "F,F,..."           retro_reset before picture F
 *   --keeps-options  the frontend does not let the core change an option (RETRO_ENVIRONMENT_SET_VARIABLE)
 *   --old-messages   the frontend has only the old message call
 *   --language N     the frontend's language, a Libretro number (0 English, 5 Italian, 14 Polish)
 *   --save-at "F:FILE,..."      after picture F the state is written to FILE, and the save folder
 *                               copied to FILE.files (the game's files are no part of a state)
 *   --load-at "F:FILE,..."      after picture F the state of FILE is loaded, the save folder first
 *                               made FILE.files again (the old one is moved aside).  Before the first of
 *                               them no key and no button is pressed: the run begins as nobody's,
 *                               and takes the keys up where the state stands
 *   --load-first "F:FILE"       the state of FILE, made after picture F, is given to the core before its
 *                               first picture, as RetroArch gives one to the second copy of the core
 *                               that it runs ahead; the pictures are counted from F + 1
 *   --second "F:FILE"   before picture F a copy of the core, FILE, is loaded beside this one with the same
 *                       content, as run-ahead's second instance is; told is what it does; then it is ended
 *   --refuse-at "F:FILE,..."    after picture F the core is given FILE as a state, which it must
 *                               refuse; the run goes on as if nothing had been asked
 *   --rewind "F:K,..."          the state after picture F is kept, loaded after picture F + K, and
 *                               the pictures from F + 1 are made again, keys and all
 *                               (F = 0: the state from before the first picture)
 *   --context "F,F,..."         the context is taken away and another given before picture F
 *   --no-gl                     an OpenGL context is refused; --gl-lacks NAME: it comes without this function
 *   --no-vk                     a Vulkan device is refused; it is there to give when built with -DFRONT_VULKAN
 *                               (front_vk.h), port/src, port/tests, port/src/host/libretro and Khronos'
 *                               headers among the includes
 *   --ahead N                   as a frontend that runs ahead: after every picture the state is
 *                               kept, N more calls are made, and the state is loaded again
 *   --disc "F:DO,..."           Disc Control before picture F, as RetroArch 1.22 calls it: DO is eject, close, a
 *                               number (the disc of that place chosen: the tray opens and closes 100 pictures later),
 *                               or a file ("Load New Disc")
 *   --every                     the state is kept after every picture, as rewind keeps it; the time
 *                               and how many bytes differ from the one before are printed at the end
 * A line of --sums: the picture's number, its size and sum (or "again"), the sum of the call's
 * sound.  Calls made ahead are not in it.
 * The core's options, button descriptions and notices are printed as they come.
 */
#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#endif
#include <dirent.h>
#include <dlfcn.h>
#include <ftw.h>
#include <unistd.h>
#include <mach/mach.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>

#include "libretro.h"

typedef struct { int frame, key, hold; } key_at;
typedef struct { int from, to; unsigned id, port; int value; } pad_at;

static struct {
    char *systems[32]; int nsystems;
    const char *core, *system, *save, *out, *wav, *sums;
    int frames, cycles, reopen, pace, fresh, shot_cycle;
    size_t stack;
    key_at keys[256]; int nkeys;
    pad_at pads[64]; int npads;
    int shots[64]; int nshots;
    const char *content;
    struct { int frame; char key[64], value[64]; int cores; } opts[64]; int nopts;
    int resets[32]; int nresets;
    struct { int frame; const char *what; } discs[32]; int ndiscs, tray_due;
    struct retro_disk_control_ext_callback disk; int has_disk;
    int contexts[32]; int ncontexts, no_gl, no_vk; const char *gl_lacks;
    struct retro_hw_render_callback hw;
    int old_messages, keeps_options, updated, language;
    struct { int frame; const char *file; } saves[64], loads[64], refuses[64]; int nsaves, nloads, nrefuses;
    struct { int frame, after; void *state; size_t size; int done; void *beside; } rewinds[32]; int nrewinds;
    int ahead, every, quiet, silent_until, first;
    const char *first_file;
    uint64_t call_sound;
    double save_time, load_time, save_longest, load_longest; long save_count, load_count, every_changed;
    double delta_sum, delta_most; int delta_most_at;   /* what a frontend's rewind would keep of a state: see `--every` */
    const struct retro_core_option_v2_definition *defs;
    /* the run */
    retro_keyboard_event_t keyboard;
    int frame, shutdown, pictures, again, geometry_w, geometry_h;
    uint64_t sound_frames, sum_sound;
    uint32_t last[640 * 520]; unsigned lw, lh;
    FILE *wav_file, *sums_file;
    double times[400000]; int ntimes;
    const char *second; int second_at;
    int card_puts;              /* files put back beside a state loaded in this process */
} F;

/* THE OPENGL CONTEXT of a core that asks for one (macOS): private, core profile, with a buffer of its own to
 * draw into, given after the load as RetroArch does; --no-gl refuses it, --context "F,F,..." takes it away
 * and gives another before picture F.  The picture is read back, its first row the lowest of the buffer. */
#ifdef __APPLE__
static CGLContextObj gl_context;
static GLuint gl_frame, gl_colour;
static uintptr_t gl_framebuffer(void) { return gl_frame; }
static retro_proc_address_t gl_function(const char *name) { if (F.gl_lacks && !strcmp(name, F.gl_lacks)) return NULL; return (retro_proc_address_t)dlsym(RTLD_DEFAULT, name); }
static void gl_give(void)
{
    const CGLPixelFormatAttribute attrs[] = { kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core, kCGLPFAAccelerated, (CGLPixelFormatAttribute)0 };
    CGLPixelFormatObj format = NULL;
    GLint n;
    if (!F.hw.context_reset || CGLChoosePixelFormat(attrs, &format, &n) || CGLCreateContext(format, NULL, &gl_context)) return;
    CGLDestroyPixelFormat(format);
    CGLSetCurrentContext(gl_context);
    glGenTextures(1, &gl_colour); glBindTexture(GL_TEXTURE_2D, gl_colour);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 640, 520, 0, GL_BGRA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(1, &gl_frame); glBindFramebuffer(GL_FRAMEBUFFER, gl_frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gl_colour, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glBindTexture(GL_TEXTURE_2D, 0);
    F.hw.context_reset();
}
static void gl_take(void)
{
    if (!gl_context) return;
    if (F.hw.context_destroy) F.hw.context_destroy();
    CGLSetCurrentContext(NULL); CGLDestroyContext(gl_context); gl_context = NULL;
}
/* what the core left set would be the frontend's trouble: told */
static void gl_read(unsigned width, unsigned height)
{
    static const GLenum bound[] = { GL_DRAW_FRAMEBUFFER_BINDING, GL_READ_FRAMEBUFFER_BINDING, GL_CURRENT_PROGRAM, GL_VERTEX_ARRAY_BINDING,
                                    GL_ARRAY_BUFFER_BINDING, GL_TEXTURE_BINDING_2D, GL_PIXEL_UNPACK_BUFFER_BINDING, GL_RENDERBUFFER_BINDING };
    static const GLenum on[] = { GL_BLEND, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_SCISSOR_TEST, GL_CULL_FACE };
    GLint v;
    for (unsigned i = 0; i < sizeof bound / sizeof *bound; i++) { glGetIntegerv(bound[i], &v); if (v) printf("picture %d: OpenGL: 0x%x is left bound to %d\n", F.frame, bound[i], v); }
    for (unsigned i = 0; i < sizeof on / sizeof *on; i++) if (glIsEnabled(on[i])) printf("picture %d: OpenGL: 0x%x is left on\n", F.frame, on[i]);
    const GLenum e = glGetError();
    if (e) printf("picture %d: OpenGL error 0x%x\n", F.frame, e);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, gl_frame);
    glReadPixels(0, 0, (GLsizei)width, (GLsizei)height, GL_BGRA, GL_UNSIGNED_BYTE, F.last);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
}
#else
static void gl_give(void) { }
static void gl_take(void) { }
static void gl_read(unsigned width, unsigned height) { (void)width; (void)height; }
#endif

#ifdef FRONT_VULKAN
#include "front_vk.h"
#else
static void vk_give(void) { }
static void vk_take(void) { }
static void vk_read(unsigned width, unsigned height) { (void)width; (void)height; }
#endif
static int is_vk(void) { return F.hw.context_type == RETRO_HW_CONTEXT_VULKAN; }
static void context_give(void) { if (is_vk()) vk_give(); else gl_give(); }
static void context_take(void) { vk_take(); gl_take(); }

static uint64_t fnv(uint64_t h, const void *p, size_t n)
{
    const unsigned char *b = p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; }
    return h;
}

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void say(enum retro_log_level level, const char *fmt, ...)
{
    static const char *const name[] = { "debug", "info", "warn", "ERROR" };
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "[core %s] ", name[level < 4 ? level : 3]);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

static unsigned long long rumble_calls, rumble_sum;
static unsigned rumble_now[2][2];
static bool rumble(unsigned port, enum retro_rumble_effect effect, uint16_t strength)
{
    if (port > 1 || effect > 1) return false;
    rumble_calls++; rumble_sum += strength; rumble_now[port][effect] = strength;
    return true;
}

/* an option's value now: the last one set at or before this picture, else the core's default; and the
   default too for a value the option as it is declared now does not have, as a frontend gives it */
static const char *option_now(const char *key)
{
    const char *value = NULL;
    for (int i = 0, last = 0; i < F.nopts; i++) {        /* (the latest; what the core set holds from then on, also in a run that went back) */
        const int at = F.opts[i].cores && F.opts[i].frame > F.frame ? F.frame : F.opts[i].frame;
        if (at <= F.frame && at >= last && !strcmp(F.opts[i].key, key)) { value = F.opts[i].value; last = at; }
    }
    for (const struct retro_core_option_v2_definition *d = F.defs; d && d->key; d++) {
        if (strcmp(d->key, key)) continue;
        int has = 0;
        for (int v = 0; value && d->values[v].value; v++) has |= !strcmp(d->values[v].value, value);
        if (!has) value = d->default_value;
    }
    return value;
}

/* which options the core has hidden (`set` -1: asked; else told).  1: hidden */
static int option_hidden(const char *key, int set)
{
    static char hidden[32][64];
    int at = -1, free_at = -1;
    for (int i = 0; i < 32; i++) { if (!strcmp(hidden[i], key)) at = i; if (!hidden[i][0] && free_at < 0) free_at = i; }
    if (set < 0) return at >= 0;
    if (set && at < 0 && free_at >= 0) snprintf(hidden[free_at], sizeof hidden[0], "%s", key);
    if (!set && at >= 0) hidden[at][0] = 0;
    return set;
}

/* The run's switches for the core: this program's own environment, every OS_... and
   OPENSCREAMER_... of it, written as lines NAME=VALUE into the file the core reads at a load,
   openscreamer/check.txt of the System directory.  The core takes none from the environment
   itself (port/src/host/libretro/libretro.c). */
extern char **environ;
static void check_switches(void)
{
    char folder[1100], path[1200];
    int n = 0;
    for (char **e = environ; e && *e; e++) n += !strncmp(*e, "OS_", 3) || !strncmp(*e, "OPENSCREAMER_", 13);
    if (!F.system) { if (n) { fprintf(stderr, "front: switches, and no --system to give them in\n"); exit(2); } return; }
    snprintf(folder, sizeof folder, "%s/openscreamer", F.system);
    snprintf(path, sizeof path, "%s/check.txt", folder);
    if (!n) { remove(path); return; }
    mkdir(folder, 0777);
    FILE *f = fopen(path, "w");
    if (!f) { fprintf(stderr, "front: %s cannot be written\n", path); exit(2); }
    for (char **e = environ; e && *e; e++)
        if (!strncmp(*e, "OS_", 3) || !strncmp(*e, "OPENSCREAMER_", 13)) fprintf(f, "%s\n", *e);
    fclose(f);
}

static void disc_tell(const char *what)
{
    char label[200] = "";
    const unsigned n = F.disk.get_num_images(), at = F.disk.get_image_index();
    if (F.disk.get_image_label && at < n) F.disk.get_image_label(at, label, sizeof label);
    printf("picture %d: disc: %s: %u of %u \"%s\", the tray %s\n", F.frame, what, at + 1, n, at < n ? label : "no disc", F.disk.get_eject_state() ? "open" : "closed");
}

/* the frontend's own steps (its disk_control_interface.c) */
static void disc_choose(unsigned index)
{
    if (!F.disk.get_eject_state()) { F.disk.set_eject_state(true); F.tray_due = F.frame + 100; }
    if (!F.disk.set_image_index(index)) printf("picture %d: disc: place %u refused\n", F.frame, index);
}
static void disc_do(const char *what)
{
    if (!strcmp(what, "eject")) { if (!F.disk.set_eject_state(true)) printf("refused\n"); }
    else if (!strcmp(what, "close")) { if (!F.disk.set_eject_state(false)) printf("refused\n"); }
    else if (what[0] >= '0' && what[0] <= '9') disc_choose((unsigned)atoi(what) - 1);
    else {
        const unsigned was = F.disk.get_image_index();
        const int closed = !F.disk.get_eject_state();
        struct retro_game_info info = { what, NULL, 0, NULL };
        if (closed) F.disk.set_eject_state(true);
        int ok = F.disk.add_image_index();
        const unsigned at = F.disk.get_num_images() - 1;
        if (ok) ok = F.disk.replace_image_index(at, &info);
        if (ok && closed) F.disk.set_eject_state(false);       /* (a file refused: it leaves the tray open) */
        if (!ok) printf("picture %d: disc: failed to append\n", F.frame);
        disc_choose(ok ? at : was);
    }
    disc_tell(what);
}

static bool environment(unsigned cmd, void *data)
{
    switch (cmd) {
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned *)data = 2; return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2: {
        const struct retro_core_options_v2 *o = data;
        if (!F.defs) for (const struct retro_core_option_v2_definition *d = o->definitions; d->key; d++) {
            printf("option %s [%s] \"%s\" / \"%s\" default %s:", d->key, d->category_key, d->desc, d->desc_categorized, d->default_value);
            for (int v = 0; d->values[v].value; v++) printf(" %s", d->values[v].value);
            printf("\n   %s\n", d->info);
        }
        else {          /* declared again: the options whose values are a loaded game's (their key says so) */
            printf("options declared again\n");
            for (const struct retro_core_option_v2_definition *d = o->definitions; d->key; d++) {
                if (!strstr(d->key, "_version_")) continue;
                printf("option %s:", d->key);
                for (int v = 0; d->values[v].value; v++) printf(" %s=\"%s\"", d->values[v].value, d->values[v].label);
                printf("\n");
            }
        }
        F.defs = o->definitions;
        return true;
    }
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY: {
        const struct retro_core_option_display *d = data;
        if (F.defs && !d->visible != !option_hidden(d->key, -1)) return true;
        option_hidden(d->key, !d->visible);
        printf("option %s %s\n", d->key, d->visible ? "shown" : "hidden");
        return true;
    }
    case RETRO_ENVIRONMENT_GET_LANGUAGE: *(unsigned *)data = (unsigned)F.language; return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable *v = data;
        v->value = option_now(v->key);
        return v->value != NULL;
    }
    case RETRO_ENVIRONMENT_SET_VARIABLE: {              /* as RetroArch: with nothing in it, the question whether it may */
        const struct retro_variable *v = data;
        if (F.keeps_options) return false;
        if (!v) return true;
        int i = 0;                      /* (one place for what the core set: a run that went back sets it at an earlier picture) */
        while (i < F.nopts && !(F.opts[i].cores && !strcmp(F.opts[i].key, v->key))) i++;
        if (i >= (int)(sizeof F.opts / sizeof F.opts[0])) return false;
        if (i == F.nopts) F.nopts++;
        snprintf(F.opts[i].key, sizeof F.opts[0].key, "%s", v->key);
        snprintf(F.opts[i].value, sizeof F.opts[0].value, "%s", v->value);
        F.opts[i].frame = F.frame;
        F.opts[i].cores = 1;
        F.updated = 1;
        printf("picture %d: the core set %s to %s\n", F.frame, v->key, v->value);
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool *)data = F.updated != 0; F.updated = 0; return true;
    case RETRO_ENVIRONMENT_GET_MESSAGE_INTERFACE_VERSION: *(unsigned *)data = F.old_messages ? 0 : 1; return true;
    case RETRO_ENVIRONMENT_SET_MESSAGE_EXT: {
        const struct retro_message_ext *m = data;
        if (F.old_messages) return false;
        printf("picture %d: NOTICE (level %d, %u ms): %s\n", F.frame, (int)m->level, m->duration, m->msg);
        return true;
    }
    case RETRO_ENVIRONMENT_SET_MESSAGE: printf("picture %d: OLD NOTICE (%u frames): %s\n", F.frame, ((const struct retro_message *)data)->frames, ((const struct retro_message *)data)->msg); return true;
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS: {
        int n = 0;
        for (const struct retro_input_descriptor *d = data; d->description; d++, n++)
            if (getenv("FRONT_BUTTONS")) printf("   port %u device %u index %u id %u: %s\n", d->port, d->device, d->index, d->id, d->description);
        printf("buttons described: %d\n", n);
        return true;
    }
    case RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION: *(unsigned *)data = 1; return true;
    case RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE: F.disk = *(const struct retro_disk_control_ext_callback *)data; F.has_disk = 1; return true;
    case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME: return true;
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback *)data)->log = say; return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: return *(enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_XRGB8888;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)data = F.system; return true;
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)data = F.save; return true;
    case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK: F.keyboard = ((struct retro_keyboard_callback *)data)->callback; return true;
    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: {
        const struct retro_system_av_info *av = data;
        printf("picture %d: %.3f pictures a second from here, sound %.0f Hz\n", F.frame, av->timing.fps, av->timing.sample_rate);
        context_take(); context_give(); /* (RetroArch makes its video anew) */
        return true;
    }
    case RETRO_ENVIRONMENT_SET_GEOMETRY: {
        const struct retro_game_geometry *g = data;
        if ((int)g->base_width != F.geometry_w || (int)g->base_height != F.geometry_h)
            printf("picture %d: the size is %u x %u from here\n", F.frame, g->base_width, g->base_height);
        F.geometry_w = (int)g->base_width; F.geometry_h = (int)g->base_height;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE: ((struct retro_rumble_interface *)data)->set_rumble_state = rumble; return true;
#ifdef __APPLE__
    case RETRO_ENVIRONMENT_SET_HW_RENDER: {
        struct retro_hw_render_callback *asked = data;
        if (asked->context_type == RETRO_HW_CONTEXT_NONE) { printf("picture %d: %s: the context is given back\n", F.frame, is_vk() ? "Vulkan" : "OpenGL"); context_take(); F.hw = *asked; return true; }
#ifdef FRONT_VULKAN
        if (asked->context_type == RETRO_HW_CONTEXT_VULKAN && !F.no_vk) { F.hw = *asked; return true; }
#endif
        if (F.no_gl || asked->context_type != RETRO_HW_CONTEXT_OPENGL_CORE) return false;
        asked->get_current_framebuffer = gl_framebuffer; asked->get_proc_address = gl_function;
        F.hw = *asked;
        return true;
    }
#endif
#ifdef FRONT_VULKAN
    case RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE: *(const void **)data = &held.face; return held.there;
#endif
    case RETRO_ENVIRONMENT_SHUTDOWN: F.shutdown = 1; return true;
    default: return false;
    }
}

static void video(const void *data, unsigned width, unsigned height, size_t pitch)
{
    if (F.quiet) return;
    if (!data) { F.again++; if (F.sums_file) fprintf(F.sums_file, "%d again", F.frame); return; }
    F.pictures++;
    F.lw = width; F.lh = height;
    if (data == RETRO_HW_FRAME_BUFFER_VALID) { if (is_vk()) vk_read(width, height); else gl_read(width, height); }
    else for (unsigned y = 0; y < height; y++) memcpy(F.last + y * width, (const char *)data + y * pitch, width * 4);
    if (F.sums_file) fprintf(F.sums_file, "%d %ux%u %016llx", F.frame, width, height,
                             (unsigned long long)fnv(14695981039346656037ull, F.last, (size_t)width * height * 4));
}

static size_t audio(const int16_t *data, size_t frames)
{
    F.sound_frames += frames;
    if (F.quiet) return frames;
    F.sum_sound = fnv(F.sum_sound ? F.sum_sound : 14695981039346656037ull, data, frames * 4);
    F.call_sound = fnv(F.call_sound ? F.call_sound : 14695981039346656037ull, data, frames * 4);
    if (F.wav_file) fwrite(data, 4, frames, F.wav_file);
    return frames;
}

static void audio_one(int16_t l, int16_t r) { int16_t f[2] = { l, r }; audio(f, 1); }
static void poll(void) { }

static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id)
{
    if (device == RETRO_DEVICE_ANALOG && index != RETRO_DEVICE_INDEX_ANALOG_BUTTON) id += 100 + 2 * index;
    else if (index != 0 && device == RETRO_DEVICE_JOYPAD) return 0;
    for (int i = 0; i < F.npads; i++) {
        const pad_at *p = &F.pads[i];
        if (F.frame <= F.silent_until) break;
        if (p->id == id && p->port == port && F.frame >= p->from && F.frame <= p->to && (device == RETRO_DEVICE_ANALOG) == (p->value != 0))
            return p->value ? (int16_t)p->value : 1;
    }
    return 0;
}

static int key_named(const char *s)
{
    static const struct { const char *name; int key; } names[] = {
        { "enter", RETROK_RETURN }, { "esc", RETROK_ESCAPE }, { "up", RETROK_UP }, { "down", RETROK_DOWN },
        { "left", RETROK_LEFT }, { "right", RETROK_RIGHT }, { "space", RETROK_SPACE }, { "backspace", RETROK_BACKSPACE },
    };
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++) if (!strcmp(s, names[i].name)) return names[i].key;
    if (s[0] == 'f' && s[1] >= '1' && s[1] <= '9') return RETROK_F1 + atoi(s + 1) - 1;
    if (s[0] >= '0' && s[0] <= '9') return atoi(s);
    return s[1] ? 0 : s[0];
}

/*
 * The Save folder beside a state.  The games' records, championship and settings are files
 * there, read again by the game when a menu or a race begins, and they are not in a state: what
 * follows a state depends on the state and on those files.  A check that loads a state in the
 * same process (pictures made ahead, going back) therefore puts the files back as they were when
 * the state was made, as it does with the folder's copy for a state loaded in another process.
 */
typedef struct { char *name; size_t size; unsigned char *bytes; } card_file;
typedef struct { card_file file[512]; int n; } card;

static void card_free(card *c)
{
    for (int i = 0; i < c->n; i++) { free(c->file[i].name); free(c->file[i].bytes); }
    c->n = 0;
}

static unsigned char *file_bytes(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    *size = 0;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc(n > 0 ? (size_t)n : 1);
    if (n > 0 && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); fclose(f); return NULL; }
    fclose(f);
    *size = n > 0 ? (size_t)n : 0;
    return b;
}

static void card_walk(card *c, const char *dir, int put)        /* put 0: read into c; 1: remove what c does not have */
{
    DIR *d = opendir(dir);
    if (!d) return;
    for (struct dirent *e; (e = readdir(d)); ) {
        char path[1200];
        struct stat st;
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (stat(path, &st)) continue;
        if (S_ISDIR(st.st_mode)) { card_walk(c, path, put); continue; }
        if (!put) {
            if (c->n == (int)(sizeof c->file / sizeof *c->file)) continue;
            c->file[c->n].bytes = file_bytes(path, &c->file[c->n].size);
            c->file[c->n].name = strdup(path);
            c->n++;
        } else {
            int known = 0;
            for (int i = 0; i < c->n && !known; i++) known = !strcmp(c->file[i].name, path);
            if (!known) unlink(path);
        }
    }
    closedir(d);
}

static void card_keep(card *c)
{
    card_free(c);
    if (F.save) card_walk(c, F.save, 0);
}

/* the files as the card has them: only what differs is written (a file's time stays otherwise) */
static void card_put(card *c)
{
    if (!F.save) return;
    for (int i = 0; i < c->n; i++) {
        size_t size;
        unsigned char *now_ = file_bytes(c->file[i].name, &size);
        if (!now_ || size != c->file[i].size || memcmp(now_, c->file[i].bytes, size)) {
            FILE *f = fopen(c->file[i].name, "wb");
            if (f) { fwrite(c->file[i].bytes, 1, c->file[i].size, f); fclose(f); F.card_puts++; }
        }
        free(now_);
    }
    card_walk(c, F.save, 1);
}

/* the save folder as one number: every file's name, size and time of writing.  A state that is
   loaded, or refused, writes no file: the game's files change only when the game saves. */
static unsigned long long files_mark(void)
{
    char cmd[1400], line[128] = "";
    if (!F.save) return 0;
    snprintf(cmd, sizeof cmd, "find '%s' -type f -exec stat -f '%%N %%z %%Fm' {} + 2>/dev/null | sort | cksum", F.save);
    FILE *p = popen(cmd, "r");
    if (p) { if (!fgets(line, sizeof line, p)) line[0] = 0; pclose(p); }
    return strtoull(line, NULL, 10);
}

static void files_same(unsigned long long before)
{
    if (files_mark() != before) printf("picture %d: A FILE WAS WRITTEN by the core while it took a state in\n", F.frame);
}

static void shot(int frame)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/picture_%06d.ppm", F.out ? F.out : ".", frame);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%u %u\n255\n", F.lw, F.lh);
    for (unsigned i = 0; i < F.lw * F.lh; i++) {
        const unsigned char rgb[3] = { (unsigned char)(F.last[i] >> 16), (unsigned char)(F.last[i] >> 8), (unsigned char)F.last[i] };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static double megabytes(void)
{
    task_vm_info_data_t info;
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&info, &count) != KERN_SUCCESS) return 0;
    return (double)info.phys_footprint / 1048576.0;
}

static int by_time(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }

static int gone(const char *path, const struct stat *st, int kind, struct FTW *at)
{
    (void)st; (void)kind;
    return at->level ? remove(path) : 0;
}

/* what the core wrote, away: only inside <save>/openscreamer, which is the test's own */
static void fresh(void)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/openscreamer", F.save);
    nftw(path, gone, 16, FTW_DEPTH | FTW_PHYS);
}

#define SYMBOL(name) __typeof__(name) *p_##name = (__typeof__(name) *)dlsym(lib, #name); if (!p_##name) { fprintf(stderr, "no %s\n", #name); return 1; }

/* the state of `file`, and the save folder as it was when the state was made, if it was kept */
static void state_in(const char *file, __typeof__(retro_unserialize) *put, __typeof__(retro_serialize_size) *size_of)
{
    FILE *f = fopen(file, "rb");
    size_t size = 0;
    void *state = NULL;
    if (f) { fseek(f, 0, SEEK_END); size = (size_t)ftell(f); fseek(f, 0, SEEK_SET); state = malloc(size ? size : 1); if (fread(state, 1, size, f) != size) size = 0; fclose(f); }
    {                               /* the save folder as it was when the state was made, if it was kept */
        char files[1024], aside[1024], cmd[2048];
        struct stat st;
        snprintf(files, sizeof files, "%s.files", file);
        if (F.save && !stat(files, &st)) {
            snprintf(aside, sizeof aside, "%s.before-%d", F.save, F.frame);
            snprintf(cmd, sizeof cmd, "cp -R '%s' '%s'", files, F.save);
            if (rename(F.save, aside) || system(cmd)) printf("picture %d: the save folder was not put back\n", F.frame);
        }
    }
    const unsigned long long files = files_mark();
    const double l0 = now();
    const bool ok = put(state, size);
    printf("picture %d: state %s, %zu bytes, %.3f ms (the core says a state is %zu bytes)\n", F.frame, ok ? "loaded" : "REFUSED", size, (now() - l0) * 1000, size_of());
    files_same(files);
    free(state);
}

/* what the second copy asks for: a context is accepted and never made, as in RetroArch 1.21; with --no-gl refused */
static bool second_environment(unsigned command, void *data)
{
    switch (command) {
    case RETRO_ENVIRONMENT_SET_HW_RENDER: printf("picture %d: the second copy asks for a context\n", F.frame); return !F.no_gl;
    case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK: case RETRO_ENVIRONMENT_SET_GEOMETRY: case RETRO_ENVIRONMENT_SHUTDOWN: return true;
    default: return environment(command, data);
    }
}
static int second(void)
{
    void *lib = dlopen(F.second, RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 1; }
    SYMBOL(retro_set_environment) SYMBOL(retro_init) SYMBOL(retro_deinit) SYMBOL(retro_load_game) SYMBOL(retro_unload_game)
    const struct retro_game_info game = { F.content, NULL, 0, NULL };
    __typeof__(F.defs) defs = F.defs;             /* the first one's, not the copy's */
    p_retro_set_environment(second_environment);
    p_retro_init();
    const bool loaded = p_retro_load_game(F.content ? &game : NULL);
    printf("picture %d: the second copy %s\n", F.frame, loaded ? "is loaded" : "refuses the game");
    if (loaded) p_retro_unload_game();
    p_retro_deinit();
    F.defs = defs;
    dlclose(lib);
    return 0;
}

static int session(int opening)
{
    void *lib = dlopen(F.core, RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 1; }
    SYMBOL(retro_set_environment) SYMBOL(retro_set_video_refresh) SYMBOL(retro_set_audio_sample)
    SYMBOL(retro_set_audio_sample_batch) SYMBOL(retro_set_input_poll) SYMBOL(retro_set_input_state)
    SYMBOL(retro_init) SYMBOL(retro_deinit) SYMBOL(retro_load_game) SYMBOL(retro_unload_game) SYMBOL(retro_run)
    SYMBOL(retro_get_system_info) SYMBOL(retro_get_system_av_info) SYMBOL(retro_api_version) SYMBOL(retro_reset)
    SYMBOL(retro_serialize_size) SYMBOL(retro_serialize) SYMBOL(retro_unserialize)
    void *kept = NULL, *before = NULL;
    size_t kept_size = 0;
    struct retro_system_info info;
    p_retro_get_system_info(&info);
    printf("opening %d: %s %s, API %u, extensions \"%s\"; %.1f MB\n", opening, info.library_name, info.library_version, p_retro_api_version(), info.valid_extensions, megabytes());
    F.defs = NULL;
    p_retro_set_environment(environment);
    p_retro_init();
    p_retro_set_video_refresh(video); p_retro_set_audio_sample(audio_one); p_retro_set_audio_sample_batch(audio);
    p_retro_set_input_poll(poll); p_retro_set_input_state(input);
    for (int cycle = 1; cycle <= F.cycles; cycle++) {
        F.frame = 0; F.shutdown = 0; F.pictures = F.again = 0; F.sound_frames = 0; F.sum_sound = 0; F.ntimes = 0;
        if (F.sums_file) fprintf(F.sums_file, "# opening %d, cycle %d\n", opening, cycle);
        if (F.fresh && (cycle > 1 || opening > 1)) fresh();
        if (F.nsystems) F.system = F.systems[(cycle - 1) % F.nsystems];
        const double load0 = now();
        const struct retro_game_info game = { F.content, NULL, 0, NULL };
        check_switches();
        memset(&F.hw, 0, sizeof F.hw);
        if (!p_retro_load_game(F.content ? &game : NULL)) {
            fprintf(stderr, "the game was not loaded (%s)\n", F.content ? F.content : F.system);
            if (!F.nsystems) return 1;
            continue;
        }
        context_give();
        struct retro_system_av_info av;
        p_retro_get_system_av_info(&av);
        const double load = now() - load0, begin = now();
        const double period = 1.0 / av.timing.fps;
        for (int i = 0; i < F.nrewinds; i++)          /* "0:K": the state from before the first picture */
            if (F.rewinds[i].frame == 0 && !F.rewinds[i].done) {
                F.frame = 0;
                F.rewinds[i].size = p_retro_serialize_size();
                F.rewinds[i].state = malloc(F.rewinds[i].size ? F.rewinds[i].size : 1);
                F.rewinds[i].beside = calloc(1, sizeof (card));
                card_keep(F.rewinds[i].beside);
                if (!F.rewinds[i].size || !p_retro_serialize(F.rewinds[i].state, F.rewinds[i].size)) { printf("picture 0: no state to go back to\n"); F.rewinds[i].done = 1; }
            }
        if (F.first) { F.frame = F.first; state_in(F.first_file, p_retro_unserialize, p_retro_serialize_size); }
        for (F.frame = F.first + 1; F.frame <= F.frames && !F.shutdown; F.frame++) {
            for (int i = 0; i < F.nkeys; i++) {
                if (!F.keyboard || F.frame <= F.silent_until) break;
                if (F.keys[i].frame == F.frame) F.keyboard(true, (unsigned)F.keys[i].key, 0, 0);
                if (F.keys[i].frame + F.keys[i].hold == F.frame) F.keyboard(false, (unsigned)F.keys[i].key, 0, 0);
            }
            for (int i = 0; i < F.nopts; i++) if (F.opts[i].frame == F.frame && F.frame > 0) F.updated = 1;
            if (F.tray_due && F.frame >= F.tray_due) { F.tray_due = 0; F.disk.set_eject_state(false); disc_tell("the tray closes"); }
            for (int i = 0; i < F.ndiscs; i++) if (F.discs[i].frame == F.frame) { if (F.has_disk) disc_do(F.discs[i].what); else printf("picture %d: no Disc Control\n", F.frame); }
            for (int i = 0; i < F.nresets; i++) if (F.resets[i] == F.frame) { const double r0 = now(); p_retro_reset(); printf("picture %d: reset, %.0f ms\n", F.frame, (now() - r0) * 1000); }
            for (int i = 0; i < F.ncontexts; i++) if (F.contexts[i] == F.frame) { context_take(); context_give(); }
            if (F.second && F.frame == F.second_at && second()) return 1;
            const double t0 = now();
            F.call_sound = 0;
            p_retro_run();
            const double took = now() - t0;
            if (F.sums_file) fprintf(F.sums_file, " %016llx\n", (unsigned long long)F.call_sound);
            /* states: kept as rewind keeps them, kept and loaded around calls made ahead */
            if (F.every || F.ahead) {
                const size_t size = p_retro_serialize_size();
                if (size != kept_size) { free(kept); free(before); kept = malloc(size ? size : 1); before = calloc(1, size ? size : 1); if (kept_size) printf("picture %d: a state is %zu bytes from here\n", F.frame, size); kept_size = size; }
                static card beside;
                if (F.ahead) card_keep(&beside);
                const double s0 = now();
                const bool ok = size && p_retro_serialize(kept, size);
                const double s1 = now() - s0;
                if (!ok) { if (F.frame % 500 == 1) printf("picture %d: no state\n", F.frame); }
                else {
                    F.save_time += s1; F.save_count++; if (s1 > F.save_longest) F.save_longest = s1;
                    if (F.every) {
                        /* the bytes that differ from the state before, and about what RetroArch's rewind keeps
                           of them: the 16-bit words that differ, and four bytes more for each stretch of them */
                        const uint16_t *a = kept, *b = before;
                        size_t words = 0, stretches = 0;
                        int in = 0;
                        for (size_t i = 0; i < size; i++) F.every_changed += ((unsigned char *)kept)[i] != ((unsigned char *)before)[i];
                        for (size_t i = 0; i < size / 2; i++) { const int d = a[i] != b[i]; words += (size_t)d; stretches += (size_t)(d && !in); in = d; }
                        const double delta = (double)(2 * words + 4 * stretches);
                        F.delta_sum += delta;
                        if (F.frame > 1 && delta > F.delta_most) { F.delta_most = delta; F.delta_most_at = F.frame; }
                        void *t = kept; kept = before; before = t;
                    }
                    if (F.ahead) {
                        F.quiet = 1;
                        for (int i = 0; i < F.ahead && !F.shutdown; i++) p_retro_run();
                        F.quiet = 0;
                        card_put(&beside);
                        const double l0 = now();
                        const bool back = p_retro_unserialize(F.every ? before : kept, size);
                        const double l1 = now() - l0;
                        F.load_time += l1; F.load_count++; if (l1 > F.load_longest) F.load_longest = l1;
                        if (l1 > 0.030) printf("picture %d: the state made here took %.0f ms to load again\n", F.frame, l1 * 1000);
                        if (!back) { printf("picture %d: the state made here was not loaded\n", F.frame); F.shutdown = 1; }
                    }
                }
            }
            for (int i = 0; i < F.nsaves; i++) if (F.saves[i].frame == F.frame) {
                const size_t size = p_retro_serialize_size();
                void *state = malloc(size ? size : 1);
                const double s0 = now();
                const bool ok = size && p_retro_serialize(state, size);
                const double s1 = now() - s0;
                FILE *f = ok ? fopen(F.saves[i].file, "wb") : NULL;
                if (f) { fwrite(state, 1, size, f); fclose(f); }
                if (f && F.save) {              /* the files beside it, as a card beside a console's state */
                    char cmd[2048];
                    snprintf(cmd, sizeof cmd, "cp -R '%s' '%s.files'", F.save, F.saves[i].file);
                    if (system(cmd)) printf("picture %d: the save folder was not copied\n", F.frame);
                }
                printf("picture %d: state %s, %zu bytes, %.3f ms\n", F.frame, f ? "kept" : "NOT kept", size, s1 * 1000);
                free(state);
            }
            for (int i = 0; i < F.nloads; i++) if (F.loads[i].frame == F.frame) {
                state_in(F.loads[i].file, p_retro_unserialize, p_retro_serialize_size);
            }
            for (int i = 0; i < F.nrefuses; i++) if (F.refuses[i].frame == F.frame) {
                FILE *f = fopen(F.refuses[i].file, "rb");
                size_t size = 0;
                void *state = NULL;
                if (f) { fseek(f, 0, SEEK_END); size = (size_t)ftell(f); fseek(f, 0, SEEK_SET); state = malloc(size ? size : 1); if (fread(state, 1, size, f) != size) size = 0; fclose(f); }
                const unsigned long long files = files_mark();
                const bool ok = p_retro_unserialize(state, size);
                printf("picture %d: %s: %s\n", F.frame, F.refuses[i].file, ok ? "LOADED, and it should not" : "refused, as it should be");
                files_same(files);
                free(state);
            }
            for (int i = 0; i < F.nrewinds; i++) {
                if (F.rewinds[i].frame == F.frame && !F.rewinds[i].done && !F.rewinds[i].state) {
                    F.rewinds[i].size = p_retro_serialize_size();
                    F.rewinds[i].state = malloc(F.rewinds[i].size ? F.rewinds[i].size : 1);
                    F.rewinds[i].beside = calloc(1, sizeof (card));
                    card_keep(F.rewinds[i].beside);
                    if (!F.rewinds[i].size || !p_retro_serialize(F.rewinds[i].state, F.rewinds[i].size)) { printf("picture %d: no state to go back to\n", F.frame); F.rewinds[i].done = 1; }
                }
                else if (F.rewinds[i].frame + F.rewinds[i].after == F.frame && !F.rewinds[i].done) {
                    card_put(F.rewinds[i].beside);
                    card_free(F.rewinds[i].beside);
                    const unsigned long long files = files_mark();
                    const double l0 = now();
                    const bool ok = p_retro_unserialize(F.rewinds[i].state, F.rewinds[i].size);
                    printf("picture %d: back to picture %d %s, %.3f ms\n", F.frame, F.rewinds[i].frame, ok ? "done" : "REFUSED", (now() - l0) * 1000);
                    files_same(files);
                    F.rewinds[i].done = 1;
                    free(F.rewinds[i].state);
                    if (ok) {
                        if (F.sums_file) fprintf(F.sums_file, "# back to %d\n", F.rewinds[i].frame);
                        /* (the state has the keys as they were held then; the script presses and lets go
                           from there on as it did) */
                        F.frame = F.rewinds[i].frame;
                    }
                }
            }
            if (F.ntimes < (int)(sizeof F.times / sizeof *F.times)) F.times[F.ntimes++] = took;
            if (took > 0.050) printf("picture %d: %.0f ms\n", F.frame, took * 1000);
            for (int i = 0; i < F.nshots; i++) if (F.shots[i] == F.frame && opening == 1 && cycle == F.shot_cycle) shot(F.frame);
            if (F.pace) { const double left = begin + F.frame * period - now(); if (left > 0) { struct timespec s = { 0, (long)(left * 1e9) }; nanosleep(&s, NULL); } }
        }
        const double ran = now() - begin;
        const int n = F.ntimes;
        double sum = 0;
        for (int i = 0; i < n; i++) sum += F.times[i];
        qsort(F.times, (size_t)n, sizeof *F.times, by_time);
        printf("opening %d cycle %d: load %.0f ms; %d calls in %.1f s (%.0f a second); pictures %d, shown again %d; "
               "sound %llu frames (%.4f a call), sum %016llx; a call: mean %.2f ms, half under %.2f, 95%% under %.2f, 99%% under %.2f, longest %.1f%s\n",
               opening, cycle, load * 1000, n, ran, n / ran, F.pictures, F.again,
               (unsigned long long)F.sound_frames, n ? (double)F.sound_frames / n : 0, (unsigned long long)F.sum_sound,
               n ? sum / n * 1000 : 0, n ? F.times[n / 2] * 1000 : 0, n ? F.times[n * 95 / 100] * 1000 : 0,
               n ? F.times[n * 99 / 100] * 1000 : 0, n ? F.times[n - 1] * 1000 : 0, F.shutdown ? "; the core asked to close" : "");
        if (F.save_count) printf("states: %ld kept, mean %.3f ms, longest %.3f ms, %zu bytes each%s\n", F.save_count, F.save_time / (double)F.save_count * 1000, F.save_longest * 1000, kept_size,
                                 F.every ? "" : "");
        if (F.every && F.save_count) printf("states: %.0f bytes differ from the state before, on average; a rewind would keep about %.0f bytes a picture, at most %.0f (picture %d)\n",
                                            (double)F.every_changed / (double)F.save_count, F.delta_sum / (double)F.save_count, F.delta_most, F.delta_most_at);
        if (F.load_count) printf("states: %ld loaded, mean %.3f ms, longest %.3f ms\n", F.load_count, F.load_time / (double)F.load_count * 1000, F.load_longest * 1000);
        if (F.card_puts) printf("files: %d put back beside a state loaded in this process (the game had written them after the state was made)\n", F.card_puts);
        context_take();
        p_retro_unload_game();
        printf("opening %d cycle %d: unloaded; %.1f MB\n", opening, cycle, megabytes());
        if (rumble_calls) printf("rumble: told %llu times, sum %llu, left at %u %u %u %u\n", rumble_calls, rumble_sum, rumble_now[0][0], rumble_now[0][1], rumble_now[1][0], rumble_now[1][1]);
    }
    p_retro_deinit();
    dlclose(lib);
    printf("opening %d: closed; %.1f MB\n", opening, megabytes());
    return 0;
}

static void *all(void *unused)
{
    (void)unused;
    static int result;
    for (int opening = 1; opening <= F.reopen && !result; opening++) result = session(opening);
    return &result;
}

int main(int argc, char **argv)
{
    F.frames = 600; F.cycles = 1; F.reopen = 1; F.shot_cycle = 1;
    if (argc < 2) { fprintf(stderr, "front CORE --system DIR --save DIR ...\n"); return 2; }
    F.core = argv[1];
    for (int i = 2; i + 1 <= argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(a, "--pace")) { F.pace = 1; continue; }
        if (!strcmp(a, "--no-gl")) { F.no_gl = 1; continue; }
        if (!strcmp(a, "--no-vk")) { F.no_vk = 1; continue; }
        if (!strcmp(a, "--fresh")) { F.fresh = 1; continue; }
        if (!strcmp(a, "--keeps-options")) { F.keeps_options = 1; continue; }
        if (!strcmp(a, "--old-messages")) { F.old_messages = 1; continue; }
        if (!strcmp(a, "--language")) { F.language = atoi(v); i++; continue; }
        if (!strcmp(a, "--every")) { F.every = 1; continue; }
        if (!strcmp(a, "--ahead")) { F.ahead = atoi(v); i++; continue; }
        if (!strcmp(a, "--refuse-at")) {
            for (char *p = strtok(strdup(v), ","); p; p = strtok(NULL, ",")) {
                char *file = strchr(p, ':');
                if (!file) continue;
                *file++ = 0;
                F.refuses[F.nrefuses].frame = atoi(p); F.refuses[F.nrefuses++].file = file;
            }
            i++; continue;
        }
        if (!strcmp(a, "--load-first")) {
            const char *file = v ? strchr(v, ':') : NULL;
            if (file) { F.first = atoi(v); F.first_file = file + 1; }
            i++; continue;
        }
        if (!strcmp(a, "--save-at") || !strcmp(a, "--load-at")) {
            for (char *p = strtok(strdup(v), ","); p; p = strtok(NULL, ",")) {
                char *file = strchr(p, ':');
                if (!file) continue;
                *file++ = 0;
                if (a[2] == 's') { F.saves[F.nsaves].frame = atoi(p); F.saves[F.nsaves++].file = file; }
                else { F.loads[F.nloads].frame = atoi(p); F.loads[F.nloads++].file = file; if (F.nloads == 1) F.silent_until = atoi(p); }
            }
            i++; continue;
        }
        if (!strcmp(a, "--rewind")) {
            for (const char *p = v; p && *p; p = strchr(p, ','), p = p ? p + 1 : NULL)
                if (sscanf(p, "%d:%d", &F.rewinds[F.nrewinds].frame, &F.rewinds[F.nrewinds].after) == 2) F.nrewinds++;
            i++; continue;
        }
        if (!strcmp(a, "--content")) { F.content = v; i++; continue; }
        if (!strcmp(a, "--second")) { F.second_at = atoi(v); F.second = strchr(v, ':') ? strchr(v, ':') + 1 : v; i++; continue; }
        if (!strcmp(a, "--gl-lacks")) { F.gl_lacks = v; i++; continue; }
        if (!strcmp(a, "--context")) { for (const char *p = v; p && *p; p = strchr(p, ','), p = p ? p + 1 : NULL) F.contexts[F.ncontexts++] = atoi(p); i++; continue; }
        if (!strcmp(a, "--reset")) { for (const char *p = v; p && *p; p = strchr(p, ','), p = p ? p + 1 : NULL) F.resets[F.nresets++] = atoi(p); i++; continue; }
        if (!strcmp(a, "--disc")) {
            for (char *p = argv[++i]; p && *p && F.ndiscs < 32; ) {
                char *colon = strchr(p, ':'), *next = strchr(p, ',');
                if (!colon) break;
                F.discs[F.ndiscs].frame = atoi(p); F.discs[F.ndiscs++].what = colon + 1;
                if (next) *next++ = 0;
                p = next;
            }
            continue;
        }
        if (!strcmp(a, "--opt") || !strcmp(a, "--opt-at")) {
            for (const char *p = v; p && *p; p = strchr(p, ','), p = p ? p + 1 : NULL) {
                int frame = 0;
                if (a[5]) { if (sscanf(p, "%d:%63[^=,]=%63[^,]", &frame, F.opts[F.nopts].key, F.opts[F.nopts].value) == 3) F.opts[F.nopts++].frame = frame; }
                else if (sscanf(p, "%63[^=,]=%63[^,]", F.opts[F.nopts].key, F.opts[F.nopts].value) == 2) F.opts[F.nopts++].frame = 0;
            }
            i++; continue;
        }
        if (!strcmp(a, "--system")) F.system = v;
        else if (!strcmp(a, "--systems")) { for (char *p = strtok(strdup(v), ","); p; p = strtok(NULL, ",")) F.systems[F.nsystems++] = p; }
        else if (!strcmp(a, "--save")) F.save = v;
        else if (!strcmp(a, "--out")) F.out = v;
        else if (!strcmp(a, "--wav")) F.wav = v;
        else if (!strcmp(a, "--sums")) F.sums = v;
        else if (!strcmp(a, "--frames")) F.frames = atoi(v);
        else if (!strcmp(a, "--cycles")) F.cycles = atoi(v);
        else if (!strcmp(a, "--shot-cycle")) F.shot_cycle = atoi(v);
        else if (!strcmp(a, "--reopen")) F.reopen = atoi(v);
        else if (!strcmp(a, "--stack")) F.stack = (size_t)atoi(v) << 20;
        else if (!strcmp(a, "--shots")) { for (const char *p = v; p && *p; p = strchr(p, ','), p = p ? p + 1 : NULL) F.shots[F.nshots++] = atoi(p); }
        else if (!strcmp(a, "--keys")) {
            for (const char *p = v; p && *p; p = strchr(p, ','), p = p ? p + 1 : NULL) {
                char name[32] = ""; int frame = 0, hold = 2;
                if (sscanf(p, "%d:%31[^:,]:%d", &frame, name, &hold) < 2) continue;
                F.keys[F.nkeys++] = (key_at){ frame, key_named(name), hold };
            }
        }
        else if (!strcmp(a, "--pad")) {
            for (const char *p = v; p && *p; p = strchr(p, ','), p = p ? p + 1 : NULL) {
                int from = 0, to = 0, value = 0; unsigned id = 0, port = 0;
                if (sscanf(p, "%d-%d:%u:%u:%d", &from, &to, &id, &port, &value) >= 3) F.pads[F.npads++] = (pad_at){ from, to, id, port, value };
            }
        }
        else { fprintf(stderr, "what is %s?\n", a); return 2; }
        i++;
    }
    if (F.wav) F.wav_file = fopen(F.wav, "wb");
    if (F.sums) F.sums_file = fopen(F.sums, "w");
    int result = 0;
    if (!F.stack) result = *(int *)all(NULL);
    else {
        unsigned char *stack = mmap(NULL, F.stack, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        memset(stack, 0xa5, F.stack);
        pthread_attr_t attr;
        pthread_t thread;
        void *back = NULL;
        pthread_attr_init(&attr);
        pthread_attr_setstack(&attr, stack, F.stack);
        pthread_create(&thread, &attr, all, NULL);
        pthread_join(thread, &back);
        result = *(int *)back;
        size_t untouched = 0;
        while (untouched < F.stack && stack[untouched] == 0xa5) untouched++;
        printf("stack: %zu bytes used of %zu\n", F.stack - untouched, F.stack);
    }
    if (getenv("FRONT_WAIT")) { fflush(stdout); sleep((unsigned)atoi(getenv("FRONT_WAIT"))); }     /* for vmmap, leaks, sample */
    if (F.wav_file) fclose(F.wav_file);
    if (F.sums_file) fclose(F.sums_file);
    return result;
}
