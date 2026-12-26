/* log.c - what a run showed and played, a line each: see log.h */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/clock.h"
#include "host/host.h"
#include "host/log.h"
#include "host/port.h"

enum { BLOCK = 1024, BLOCKS = 11 };          /* the sound is hashed as a device takes it: 1024 frames at a time */

typedef struct {
    FILE    *file;
    int      second;                /* the log of the second of two cores in one process */
    int      pictures, width, height;
    uint64_t picture_hash;
    int16_t  block[BLOCK * 2];
    int      block_frames;
    uint64_t sound_blocks, sound_hash;
} host_log;

/* set before the program's state is saved: the pointer comes back between the parts, and what
   it points at is never put back */
static host_log *g_log;

static uint64_t hash_bytes(const void *p, size_t n, uint64_t h)
{
    const uint8_t *b = p;
    uint64_t lane[4] = { h ^ 0x9e3779b97f4a7c15u, h ^ 0xc2b2ae3d27d4eb4fu, h ^ 0x165667b19e3779f9u, h ^ 0x27d4eb2f165667c5u }, v;
    for (; n >= 32; n -= 32, b += 32)
        for (int i = 0; i < 4; i++) {
            memcpy(&v, b + 8 * i, 8);
            lane[i] = (lane[i] ^ v) * 0xff51afd7ed558ccdu;
            lane[i] ^= lane[i] >> 32;
        }
    for (; n; n--) lane[0] = (lane[0] ^ *b++) * 0x100000001b3u;
    for (int i = 1; i < 4; i++) { lane[0] = (lane[0] ^ lane[i]) * 0xc4ceb9fe1a85ec53u; lane[0] ^= lane[0] >> 29; }
    return lane[0];
}

/* A frontend may load a core twice into one process (RetroArch's run-ahead on a second
   instance).  The two share no variable, only the process's environment: the first to open a
   log says so there, and the other writes <file>.2 instead of the same file from its start. */
static void held_say(const char *path)
{
#ifdef _WIN32
    _putenv_s("OS_HOSTLOG_HELD", path);
#else
    (setenv)("OS_HOSTLOG_HELD", path, 1);
#endif
}

void host_log_open(const char *path)
{
    char other[1024];
    if (g_log || !path) return;
    const char *held = host_switch("OS_HOSTLOG_HELD");
    const int second = held && held[0] && !strcmp(held, path);
    if (second) { snprintf(other, sizeof other, "%s.2", path); path = other; }
    FILE *f = (fopen)(path, "w");
    if (!f) { fprintf(stderr, "OS_HOSTLOG: cannot write %s\n", path); return; }
    g_log = os_keep_calloc(1, sizeof *g_log);
    if (!g_log) { fclose(f); return; }
    g_log->file = f;
    g_log->second = second;
    if (!second) held_say(path);
}

void host_log_close(void)
{
    if (!g_log) return;
    if (!g_log->second) held_say("");
    fclose(g_log->file);
    os_keep_free(g_log);
    g_log = NULL;
}

void host_log_picture(const uint32_t *pixels, int width, int height)
{
    if (!g_log) return;
    g_log->width = width; g_log->height = height;
    g_log->picture_hash = hash_bytes(pixels, (size_t)width * (size_t)height * 4, (uint64_t)width << 32 | (uint32_t)height);
}

void host_log_shown(void)
{
    if (!g_log) return;
    fprintf(g_log->file, "picture %d %llu %dx%d %016llx\n", g_log->pictures++, (unsigned long long)host_ms(),
            g_log->width, g_log->height, (unsigned long long)g_log->picture_hash);
    fflush(g_log->file);
}

void host_log_sound(const int16_t *frames, int count)
{
    if (!g_log) return;
    while (count > 0) {
        int n = BLOCK - g_log->block_frames;
        if (n > count) n = count;
        memcpy(g_log->block + 2 * g_log->block_frames, frames, (size_t)n * 2 * sizeof *frames);
        g_log->block_frames += n; frames += 2 * n; count -= n;
        if (g_log->block_frames < BLOCK) break;
        g_log->block_frames = 0;
        g_log->sound_hash = hash_bytes(g_log->block, sizeof g_log->block, g_log->sound_hash);
        if (++g_log->sound_blocks % BLOCKS == 0) {
            fprintf(g_log->file, "sound %llu %llu %016llx\n", (unsigned long long)(g_log->sound_blocks / BLOCKS - 1),
                    (unsigned long long)host_ms(), (unsigned long long)g_log->sound_hash);
            g_log->sound_hash = 0;                /* each line by itself: a difference shows where it is, and how long */
        }
    }
}
