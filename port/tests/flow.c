/*
 * flow.c - a check of the bridge (engine/flow.c) without a game: parts that show pictures, one
 * after another; os_go from inside one; the hand-over to another game; a game that cannot go on
 * (os_fail) from deep inside a part, told once, answered as the end with 1, and nothing after
 * it run; a stop in the middle and a start after it.
 *
 * What the bridge asks of host/port.c, the sound and the graphics card is answered below, by
 * counters.  No game data.
 */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/flow.h"
#include "host/host.h"
#include "host/port.h"

static int g_game = OS_GAME_SCREAMER, g_next, g_next_argc, g_closed, g_restored, g_told, g_after, g_usable = 1;
static char *g_args[4] = { "flow", "one", "two", NULL };
static char g_said[200];

void *os_keep_calloc(size_t n, size_t each) { return (calloc)(n, each); }
void os_keep_free(void *p) { (free)(p); }
int  os_game(void) { return g_game; }
int  os_argc(void) { return g_next ? g_next_argc : 1; }
char **os_argv(void) { return g_args; }
int  os_has_next(void) { return g_next; }
void os_next_done(void) { g_next = 0; }
void os_next(int argc, const char *a1, const char *a2) { (void)a1; (void)a2; g_next = 1; g_next_argc = argc; }
void os_state_restore(void) { g_restored++; }
int  os_both_games(void) { return 1; }
int  launcher_due(void) { return 0; }
int  os_select_game(int g) { if (g_usable) g_game = g; return g_usable; }
void os_select_renderer(int renderer, int highcolor) { (void)renderer; (void)highcolor; }
const char *os_getenv(const char *name) { return strcmp(name, "OS_GAME_CHOSEN") ? NULL : "1"; }
const char *os_option_now(const char *name) { return os_getenv(name); }
int  os_unsetenv(const char *name) { (void)name; return 0; }
int  os_setenv(const char *name, const char *value, int overwrite) { (void)name; (void)value; (void)overwrite; return 0; }
void res_started(void) { }
const char *os_option(const char *name) { return os_getenv(name); }
void os_option_set(const char *name, const char *value) { (void)name; (void)value; }
uint64_t os_content_identity(void) { return 0; }
void os_writes_held(int on) { (void)on; }
void glide_close(void) { }
void snd_close(void) { g_closed++; }
void host_show(void) { assert(!"a picture shown past the host's loop"); }
void host_error(const char *text, const char *window) { (void)window; g_told++; snprintf(g_said, sizeof g_said, "%s", text); }

/* some calls down, with the stack in use, as a loader finds a file missing */
static void deep(int n)
{
    volatile char room[4096];
    room[n] = (char)n;
    if (n) deep(n - 1); else os_fail("no such thing\n");
    room[0] = 1; g_after++;
}

/* Three parts, each a picture or two and then its way out: the first leaves by os_go from inside
   its step, the second names the third and ends with an answer, the third is another game's
   part, or the end of it all */
static int g_part, g_pictures;
static os_step_next part_step(void *state, int *code)
{
    (void)state;
    if (g_pictures++ == 0) return OS_STEP_PICTURE;
    if (g_part == 1) { os_go(2, NULL, NULL); g_after++; }                       /* the first: on to the second, from inside */
    if (g_part == 2) {                                                          /* the second names the third and ends */
        if (g_pictures == 2) return OS_STEP_PICTURE;
        os_next(3, NULL, NULL); *code = 5; return OS_STEP_OVER;
    }
    if (g_game == OS_GAME_RALLY) { os_return_to_launcher(); return OS_STEP_OVER; }      /* the third: another game's part ... */
    os_next(1, NULL, NULL);                                                     /* (one that was named does not follow a failure) */
    deep(20);                                                                   /* ... or the end of it */
    return OS_STEP_OVER;
}

static int part(int argc, char **argv)
{
    (void)argv;
    g_part = argc; g_pictures = 0;
    os_flow_steps(part_step, NULL);
    return 0;
}

/* A part with a turn that has no picture: three pictures and that turn, then the second part
   above (argc 2); from its third picture it leaves by os_go, from inside a step. */
static int g_steps;
static os_step_next step(void *state, int *code)
{
    int *count = state;
    if (++*count == 3) return OS_STEP_ON;
    if (*count == 5 && g_steps == 2) { os_go(2, NULL, NULL); g_after++; }
    if (*count == 5) { os_next(2, NULL, NULL); *code = 9; return OS_STEP_OVER; }
    return OS_STEP_PICTURE;
}

static int stepped(int argc, char **argv)
{
    static int count;
    if (argc != 1) return part(argc, argv);
    count = 0;
    os_flow_steps(step, &count);
    return 0;
}

/* to the end; the pictures on the way */
static os_frame_out run(os_flow *flow, int *pictures)
{
    os_frame_out out;
    for (*pictures = 0;;) {
        os_flow_frame(flow, &out);
        *pictures += out.picture;
        if (out.next != OS_FRAME_ON) return out;
    }
}

int main(void)
{
    const os_start how = { 1, g_args };
    int pictures;
    os_frame_out out;

    os_flow *flow = os_flow_start(part, 1u << OS_GAME_SCREAMER, &how);
    out = run(flow, &pictures);
    assert(pictures == 4 && out.next == OS_FRAME_END && out.code == 1);
    assert(g_told == 1 && !strcmp(g_said, "no such thing\n") && !g_after);
    assert(g_restored == 2 && g_closed == 2);                                   /* between the parts */
    os_flow_stop(flow);
    assert(g_restored == 3 && g_closed == 3);
    puts("PASS a game that cannot go on: told once, ends with 1, no part after it");

    g_next = 0;
    flow = os_flow_start(part, 1u << OS_GAME_SCREAMER, &how);
    os_flow_frame(flow, &out);
    assert(out.picture && out.next == OS_FRAME_ON);
    os_flow_stop(flow);
    puts("PASS stopped in the middle");

    g_next = 0; g_game = OS_GAME_RALLY;
    flow = os_flow_start(part, 1u << OS_GAME_RALLY, &how);
    out = run(flow, &pictures);
    assert(pictures == 4 && out.next == OS_FRAME_GAME && out.game == OS_GAME_SCREAMER && g_told == 1);
    os_flow_stop(flow);
    puts("PASS over to another game");

    for (g_steps = 1; g_steps <= 2; g_steps++) {
        g_next = 0; g_game = OS_GAME_SCREAMER; g_told = 0; g_after = 0;
        flow = os_flow_start(stepped, 1u << OS_GAME_SCREAMER, &how);
        os_flow_frame(flow, &out);
        assert(out.picture && out.next == OS_FRAME_ON);
        out = run(flow, &pictures);
        /* two more of the steps (the turn without a picture is not seen from outside), then the other parts to their end */
        assert(pictures == 2 + 3 && out.next == OS_FRAME_END && out.code == 1 && g_told == 1 && !g_after);
        os_flow_stop(flow);
    }
    puts("PASS a part by steps: its pictures, a turn without one, its end and os_go from a step");

    g_next = 0; g_game = OS_GAME_RALLY; g_usable = 0;
    flow = os_flow_start(part, 1u << OS_GAME_RALLY, &how);
    out = run(flow, &pictures);
    assert(out.next == OS_FRAME_END && out.code == 1 && g_told == 1 && !g_after);
    os_flow_stop(flow);
    puts("PASS the other game's files cannot be used: the end");
    return 0;
}
