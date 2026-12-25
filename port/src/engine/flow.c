/*
 * flow.c - the bridge (flow.h): a game's parts one after another on a coroutine, a stop at
 * each picture.
 *
 * What runs on the coroutine is what main() used to do itself: a part, then the sound closed
 * and the program's state put back, then the part it named.  os_go still leaves a part from
 * anywhere inside it (a longjmp to the loop below, on the coroutine's own stack), and so does
 * os_fail, after which no part follows: a game never ends the program itself.
 *
 * THE STACK is 8 MB, the size a program's first thread has on macOS and Linux.  Only what is
 * used is ever real memory.  OS_FLOWLOG=1 prints how much was used when the flow is stopped.
 *
 * Variables of the program in this file are put back with all the others between the parts
 * (os_state_restore): g_flow and g_next_part are set again each time round.  The flow itself
 * is the C library's memory and stays.
 */

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>

#include "engine/content_profile.h"
#include "engine/coroutine.h"
#include "engine/flow.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/raster.h"
#include "common/sound.h"
#include "launcher/launcher_engine.h"

enum { FLOW_STACK = 8 << 20 };

struct os_flow {
    os_coroutine *routine;
    os_part  *part;
    unsigned  games;
    int       argc;
    char    **argv;
    int       began;                    /* the first part has its arguments */
    int       shown;                    /* a part stopped at a picture */
    int       code;                     /* the last part's answer */
    int       other;                    /* the engine whose part was asked for, not one of `games`; -1: none */
    int       failed;                   /* os_fail: no part follows */
};

static os_flow *g_flow;                 /* the one that is running its parts now */
jmp_buf *g_next_part;                   /* where os_go() jumps back to: the loop in parts() */

/* run another part of the program next (a1 / a2: its arguments), from a clean
   slate; does not come back */
void os_go(int argc, const char *a1, const char *a2)
{
    glide_close();
    os_next(argc, a1, a2);
    longjmp(*g_next_part, 1);
}

/* A part's code finds out that the game cannot go on.  Outside a flow -- a check that links the
   part by itself -- there is nobody to answer to, and the check ends. */
_Noreturn void os_fail(const char *text)
{
    if (text) host_error(text, NULL);
    glide_close();
    os_flow *flow = g_flow;
    if (flow && os_coroutine_inside(flow->routine)) {
        flow->code = 1; flow->failed = 1;
        longjmp(*g_next_part, 1);
    }
    exit(1);
}

int os_flow_due(void)
{
    return launcher_due() ? OS_ENGINE_LAUNCHER : os_game();
}

/* back to the launcher when a game it started is left: its part is the next, if there is one */
void os_return_to_launcher(void)
{
    if (!os_both_games() || !getenv("OS_GAME_CHOSEN")) return;
    unsetenv("OS_GAME_CHOSEN");
    unsetenv("OS_FROM_RACE");
    unsetenv("OS_INTRO");
    unsetenv("OS_INTRO_DONE");
    if (!os_select_game(OS_GAME_SCREAMER)) os_fail(NULL);
    os_select_renderer(0, 0);
    os_next(1, NULL, NULL);
}

/*
 * A picture is finished.  On a flow the part stops here until the host has shown it and asks
 * for the next; the host's loop does the showing (host_show).  A part that somebody runs
 * without a flow -- a check that links it by itself -- has it shown from where it stands.
 */
void host_present(void)
{
    os_flow *flow = g_flow;
    if (flow && os_coroutine_inside(flow->routine)) {
        flow->shown = 1;
        os_coroutine_yield(flow->routine);
        return;
    }
    host_show();
}

static void parts(void *with)
{
    os_flow *flow = with;
    static jmp_buf back;                     /* (static: it is put back with everything else, and set again below) */
    for (;;) {
        g_flow = flow;
        g_next_part = &back;
        if (setjmp(back) == 0) {
            int ac = flow->began ? os_argc() : flow->argc;
            char **av = flow->began ? os_argv() : flow->argv;
            flow->began = 1;
            os_next_done();
            flow->code = flow->part(ac, av);
            glide_close();
            if (!os_has_next()) return;
        }
        if (flow->failed) return;
        if (!(flow->games & 1u << os_flow_due())) { flow->other = os_flow_due(); return; }   /* another engine's: the host stops this one */
        snd_close();
        os_state_restore();
    }
}

os_flow *os_flow_start(os_part *part, unsigned games, const os_start *how)
{
    os_flow *flow = os_keep_calloc(1, sizeof *flow);
    if (!flow) return NULL;
    flow->part = part; flow->games = games; flow->other = -1;
    flow->argc = how->argc; flow->argv = how->argv;
    flow->routine = os_coroutine_new(parts, flow, FLOW_STACK);
    if (!flow->routine) { (free)(flow); return NULL; }
    return flow;
}

void os_flow_frame(os_flow *flow, os_frame_out *out)
{
    flow->shown = 0;
    const int on = os_coroutine_resume(flow->routine);
    out->picture = flow->shown;
    out->place = OS_PLACE_UNKNOWN;           /* (the parts do not say where they are) */
    out->game = flow->other < 0 ? 0 : flow->other;
    out->code = flow->code;
    out->next = on ? OS_FRAME_ON : flow->other >= 0 ? OS_FRAME_GAME : OS_FRAME_END;
}

size_t os_flow_stack_used(const os_flow *flow)
{
    return os_coroutine_stack_used(flow->routine);
}

void os_flow_stop(os_flow *flow)
{
    if (!flow) return;
    if (getenv("OS_FLOWLOG")) { printf("flow: %zu bytes of stack used\n", os_flow_stack_used(flow)); fflush(stdout); }
    const int other = flow->other;
    os_coroutine_free(flow->routine);        /* (a part left in the middle is not unwound: what it held goes below) */
    (free)(flow);
    g_flow = NULL;
    if (other < 0) res_started();            /* an orderly end: the mark of a start in high resolution does not stay
                                                (a part that hands over has seen to it, as between two parts) */
    glide_close();
    snd_close();
    os_state_restore();
}
