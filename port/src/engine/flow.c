/*
 * flow.c - the flow (flow.h): a game's parts one after another, each on by one picture a call.
 *
 * What a call of os_flow_frame does is what main() used to do itself: a part, then the sound
 * closed and the program's state put back, then the part it named -- stopping where a picture
 * is ready.  A part begins on the host's own stack and says how it goes on:
 *
 *   by steps (os_flow_steps)   its step is called from here, once a picture, and returns
 *   as a loop (os_flow_loop)   its routine runs on a coroutine of its own and stops where it
 *                              presents a picture (os_flow_present): Screamer 2's own menu
 *   not at all                 it returns its answer at once
 *
 * os_go still leaves a part from anywhere inside it -- a longjmp to the turn below, or to the
 * loop's own entry when it is called on the coroutine -- and so does os_fail, after which no
 * part follows: a game never ends the program itself.
 *
 * A LOOP'S STACK is 8 MB, the size a program's first thread has on macOS and Linux.  Only what
 * is used is ever real memory.  OS_FLOWLOG=1 prints how much the loops used when the flow is
 * stopped.
 *
 * Variables of the program in this file are put back with all the others between the parts
 * (os_state_restore): g_flow and g_next_part are set again each turn.  The flow itself is kept
 * memory and stays.
 */

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

/* what a part was begun with: its arguments and the flow's marks; the engine's record beside
   them is a block of its own (os_flow.begun_inputs) */
enum { BEGUN_MARKS = 8, BEGUN_NOTHING = -1 };
typedef struct {
    int32_t argc;                           /* BEGUN_NOTHING: a state from before the first part (os_flow_save) */
    char    arg[2][256];
    struct { int32_t there; char value[60]; } mark[BEGUN_MARKS];
} begun;

struct os_flow {
    os_part  *part;
    unsigned  games;
    int       argc;
    char    **argv;
    int       began;                    /* the first part has its arguments */
    int       inside;                   /* a part's code is running: os_go and os_fail have somewhere to go */
    int       shown;                    /* a picture is ready for the host */
    int       code;                     /* the last part's answer */
    int       other;                    /* the engine whose part was asked for, not one of `games`; -1: none */
    int       failed;                   /* os_fail: no part follows */
    int       over;                     /* no part follows: the flow has ended */
    /* how the part in hand goes on: by steps ... */
    os_step  *step;
    void     *state;
    /* ... or as a loop on its coroutine */
    os_coroutine *loop;
    os_part  *loop_part;
    int       loop_argc;
    char    **loop_argv;
    int       loop_left;                /* it was left by os_go or os_fail, not by its end */
    size_t    stack_used;               /* the most a loop has used */
    /* its state (flow.h) */
    const os_flow_states *states;
    begun     begun;                    /* the part in hand */
    unsigned char *begun_inputs;        /* a block of states->inputs, as the part in hand found them */
    size_t    inputs_size;
    int       loading;                  /* a state's part is being begun again */
    jmp_buf   back, loop_back;          /* where os_go and os_fail jump to: the turn, the loop's entry */
};

static os_flow *g_flow;                 /* the one that is running its parts now */
jmp_buf *g_next_part;                   /* where os_go() jumps back to */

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
    if (flow && flow->inside) {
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
 * A loop's picture is finished.  On its coroutine the loop stops here until the host has shown
 * it and asks for the next; the host's loop does the showing (host_show).  A loop that somebody
 * runs without a flow -- a check that links it by itself -- has it shown from where it stands.
 */
void os_flow_present(void)
{
    os_flow *flow = g_flow;
    if (flow && flow->loop && os_coroutine_inside(flow->loop)) {
        flow->shown = 1;
        os_coroutine_yield(flow->loop);
        return;
    }
    host_show();
}

/* the part in hand goes on by steps */
void os_flow_steps(os_step *step, void *state)
{
    os_flow *flow = g_flow;
    if (flow && flow->inside) { flow->step = step; flow->state = state; return; }
    /* nobody's flow: the steps are taken where the part stands, each picture shown at once */
    int code = 0;
    for (;;) {
        const os_step_next next = step(state, &code);
        if (next == OS_STEP_OVER) return;
        if (next == OS_STEP_PICTURE) host_show();
    }
}

static void begun_take(os_flow *flow, int argc, char **argv);

/* what runs on a loop's coroutine */
static void loop_entry(void *with)
{
    os_flow *flow = with;
    if (setjmp(flow->loop_back) == 0) flow->code = flow->loop_part(flow->loop_argc, flow->loop_argv);
    else flow->loop_left = 1;
}

/* the part in hand goes on as a loop of its own */
int os_flow_loop(os_part *loop, int argc, char **argv)
{
    os_flow *flow = g_flow;
    if (!flow || !flow->inside) return loop(argc, argv);     /* nobody's flow: it runs where the part stands */
    flow->loop_part = loop; flow->loop_argc = argc; flow->loop_argv = argv; flow->loop_left = 0;
    flow->loop = os_coroutine_new(loop_entry, flow, FLOW_STACK);
    if (!flow->loop) os_fail("openscreamer: no memory for a part of the game\n");
    return 0;
}

/* the part in hand has ended: nothing of it stays */
static void part_gone(os_flow *flow)
{
    if (flow->loop) {
        if (getenv("OS_FLOWLOG")) {          /* (the measure reads the whole stack: only when asked for) */
            const size_t used = os_coroutine_stack_used(flow->loop);
            if (used > flow->stack_used) flow->stack_used = used;
        }
        os_coroutine_free(flow->loop);       /* (a loop left in the middle is not unwound: what it held goes with the state) */
    }
    flow->loop = NULL; flow->step = NULL; flow->state = NULL;
}

/*
 * On by one turn: a part begun, or the part in hand gone on with to its next picture, or to its
 * end -- after which the sound is closed and the program's state put back for the part it named,
 * or the flow is over.
 */
static void turn(os_flow *flow)
{
    g_flow = flow;
    flow->inside = 1;
    if (setjmp(flow->back) == 0) {
        if (flow->loop) {
            g_next_part = &flow->loop_back;
            if (os_coroutine_resume(flow->loop)) { flow->inside = 0; return; }      /* (it stopped at a picture) */
            g_next_part = &flow->back;
            if (flow->loop_left) goto left;
        } else if (flow->step) {
            g_next_part = &flow->back;
            int code = 0;
            const os_step_next next = flow->step(flow->state, &code);
            if (next != OS_STEP_OVER) { flow->shown = next == OS_STEP_PICTURE; flow->inside = 0; return; }
            flow->code = code;
        } else {
            g_next_part = &flow->back;
            int ac = flow->began ? os_argc() : flow->argc;
            char **av = flow->began ? os_argv() : flow->argv;
            flow->began = 1;
            os_next_done();
            begun_take(flow, ac, av);
            flow->code = flow->part(ac, av);
            if (flow->loop || flow->step) { flow->inside = 0; return; }             /* it goes on, by steps or as a loop */
        }
        /* the part has come to its end */
        glide_close();
        if (!os_has_next()) flow->over = 1;
    }
left:
    flow->inside = 0;
    part_gone(flow);
    if (flow->over) return;
    if (flow->failed) { flow->over = 1; return; }
    if (!(flow->games & 1u << os_flow_due())) { flow->other = os_flow_due(); flow->over = 1; return; }   /* another engine's: the host stops this one */
    snd_close();
    os_state_restore();
}

/* ---- the flow's state ---- */

static os_flow *g_stated;               /* the flow whose state is being sized, written or read */

static void marks_take(const os_flow *flow, begun *b)
{
    const char *const *names = flow->states->marks;
    for (int i = 0; i < BEGUN_MARKS; i++) b->mark[i].there = 0, memset(b->mark[i].value, 0, sizeof b->mark[i].value);
    for (int i = 0; names && names[i] && i < BEGUN_MARKS; i++) {
        const char *value = os_option(names[i]);
        b->mark[i].there = value != NULL;
        if (value) snprintf(b->mark[i].value, sizeof b->mark[i].value, "%s", value);
    }
}

static void marks_give(const os_flow *flow, const begun *b)
{
    const char *const *names = flow->states->marks;
    for (int i = 0; names && names[i] && i < BEGUN_MARKS; i++)
        if (b->mark[i].there) setenv(names[i], b->mark[i].value, 1);       /* (as the parts set them: the answers the
                                                                              code remembers are asked for again) */
        else unsetenv(names[i]);
}

static os_state_whose inputs_whose(void)
{
    const os_state_whose whose = { 0, 0, 0 };       /* (a block inside a block: the outer one says whose) */
    return whose;
}

/* a part is about to begin: what it is begun with is kept */
static void begun_take(os_flow *flow, int argc, char **argv)
{
    if (!flow->states) return;
    begun *b = &flow->begun;
    memset(b, 0, sizeof *b);
    b->argc = argc;
    for (int i = 0; i < 2 && i + 1 < argc; i++) snprintf(b->arg[i], sizeof b->arg[i], "%s", argv[i + 1]);
    marks_take(flow, b);
    const os_state_whose whose = inputs_whose();
    if (flow->begun_inputs) os_state_write(flow->states->inputs, &whose, flow->begun_inputs, flow->inputs_size);
}

void os_flow_states_set(os_flow *flow, const os_flow_states *states)
{
    flow->states = states;
    flow->inputs_size = os_state_size(states->inputs);
    flow->begun_inputs = os_keep_calloc(1, flow->inputs_size);
}

int os_flow_loading(void) { return g_flow && g_flow->loading; }

/* a part's set-up has put into the engine's kept record what it found in a file of the player's
   and loads by: from here on that is what the part was begun with */
void os_flow_found(void)
{
    os_flow *flow = g_flow;
    if (!flow || !flow->states || !flow->begun_inputs || flow->loading) return;
    const os_state_whose whose = inputs_whose();
    os_state_write(flow->states->inputs, &whose, flow->begun_inputs, flow->inputs_size);
}

/*
 * The flow's own list: what the part in hand was begun with (so that it can be begun again),
 * then the marks as they stand and the part that was named to follow, if one was.  The size is
 * the same wherever the flow stands.
 */
void os_flow_state(os_state *io)
{
    os_flow *flow = g_stated;
    begun b;
    struct { int32_t there, argc; char arg[2][256]; } next;
    memset(&b, 0, sizeof b);
    memset(&next, 0, sizeof next);
    if (os_state_writing(io)) {
        marks_take(flow, &b);
        next.there = os_has_next();
        if (next.there) {
            char **av = os_argv();
            next.argc = os_argc();
            for (int i = 0; i < 2 && i + 1 < next.argc; i++) snprintf(next.arg[i], sizeof next.arg[i], "%s", av[i + 1]);
        }
    }
    os_state_pass(io, flow ? &flow->begun : NULL, sizeof flow->begun);          /* (read before the lists: os_flow_load) */
    os_state_pass(io, flow ? flow->begun_inputs : NULL, flow ? flow->inputs_size : 0);
    os_state_var(io, b.mark);
    os_state_var(io, next);
    if (os_state_reading(io)) {
        marks_give(flow, &b);
        if (next.there) os_next(next.argc, next.argc > 1 ? next.arg[0] : NULL, next.argc > 2 ? next.arg[1] : NULL);
        else os_next_done();
    }
}

static os_state_whose whose_of(const os_flow *flow)
{
    os_state_whose whose;
    whose.game = (uint32_t)os_game();
    whose.edition = flow->states->edition ? flow->states->edition() : 0;
    whose.content = os_content_identity();
    return whose;
}

size_t os_flow_save_size(os_flow *flow)
{
    if (!flow->states) return 0;
    g_stated = flow;
    return os_state_size(flow->states->pieces);
}

int os_flow_save(os_flow *flow, void *block, size_t size)
{
    if (!flow->states || flow->loop || flow->over) return 0;
    if (!flow->step) {
        if (flow->began) return 0;          /* no part in hand that goes by steps */
        /* Nothing is begun yet (a frontend's rewind asks for its first state before the first
           picture): the state says so, with the marks and the engine's record as they stand.
           Loading it is the flow before its first part again. */
        begun *b = &flow->begun;
        const os_state_whose inner = inputs_whose();
        memset(b, 0, sizeof *b);
        b->argc = BEGUN_NOTHING;
        marks_take(flow, b);
        if (!os_state_write(flow->states->inputs, &inner, flow->begun_inputs, flow->inputs_size)) return 0;
    }
    os_state_whose whose = whose_of(flow);
    if (!flow->step) whose.edition = OS_STATE_NO_EDITION;       /* (colours and size are the first part's to choose) */
    g_stated = flow;
    return os_state_write(flow->states->pieces, &whose, block, size);
}

int os_flow_load(os_flow *flow, const void *block, size_t size)
{
    if (!flow->states || flow->loop || flow->over) return 0;
    os_state_whose whose = whose_of(flow);
    int nothing = 0;                        /* the state is from before the first part */
    g_stated = flow;
    if (!os_state_fits(flow->states->pieces, &whose, block, size)) {
        os_state_whose none = whose;
        none.edition = OS_STATE_NO_EDITION;
        if (!os_state_fits(flow->states->pieces, &none, block, size)) return 0;
        nothing = 1;
    }
    /* what the state's part was begun with: the first bytes of the first piece, the flow's */
    const unsigned char *at = (const unsigned char *)block + os_state_head_size();
    begun was;
    memcpy(&was, at, sizeof was);
    at += sizeof was;
    if (nothing != (was.argc == BEGUN_NOTHING)) {       /* (the head and the flow's piece must say the same) */
        whose.edition = nothing ? whose.edition : OS_STATE_NO_EDITION;
        os_state_fits(flow->states->pieces, &whose, block, size);       /* (for what it says of the refusal) */
        return 0;
    }
    if (nothing) whose.edition = OS_STATE_NO_EDITION;
    const int same = flow->step && !memcmp(&was, &flow->begun, sizeof was)
                  && !memcmp(at, flow->begun_inputs, flow->inputs_size);
    if (was.argc == BEGUN_NOTHING) {
        /* a state from before the first part: the part in hand is over, as between two parts, and
           the next turn begins the flow's first part as the start did; the lists are not read */
        const os_state_whose inner = inputs_whose();
        if (!os_state_fits(flow->states->inputs, &inner, at, flow->inputs_size)) return 0;     /* (before anything is touched) */
        if (flow->began) {
            part_gone(flow);
            glide_close();
            snd_close();
            os_state_restore();
        }
        marks_give(flow, &was);
        if (!os_state_read(flow->states->inputs, &inner, at, flow->inputs_size)) return 0;
        /* the lists as they stood then: the clock, the random numbers and whatever else outlives
           a part are the start's again (what is the part's own was put back just above) */
        g_stated = flow;
        if (!os_state_read(flow->states->pieces, &whose, block, size)) return 0;
        os_next_done();
        flow->began = 0;
        flow->shown = 0;
        flow->code = 0;
        return 1;
    }
    if (!same) {
        /* the part in hand is over, as between two parts; then the state's part, begun as it was */
        const os_state_whose inner = inputs_whose();
        if (!os_state_fits(flow->states->inputs, &inner, at, flow->inputs_size)) return 0;     /* (before anything is touched) */
        if (flow->began) {
            part_gone(flow);
            glide_close();
            snd_close();
            os_state_restore();
        }
        marks_give(flow, &was);
        if (!os_state_read(flow->states->inputs, &inner, at, flow->inputs_size)) return 0;
        os_next(was.argc > 0 ? was.argc : 1, was.argc > 1 ? was.arg[0] : NULL, was.argc > 2 ? was.arg[1] : NULL);
        flow->began = 1;
        flow->loading = 1;
        os_writes_held(1);
        turn(flow);
        os_writes_held(0);
        flow->loading = 0;
        flow->shown = 0;
        if (!flow->step || flow->over) {
            host_error("openscreamer: the saved state's part of the game could not be begun again\n", NULL);
            return 0;
        }
    }
    g_stated = flow;
    return os_state_read(flow->states->pieces, &whose, block, size);
}

os_flow *os_flow_start(os_part *part, unsigned games, const os_start *how)
{
    os_flow *flow = os_keep_calloc(1, sizeof *flow);
    if (!flow) return NULL;
    flow->part = part; flow->games = games; flow->other = -1;
    flow->argc = how->argc; flow->argv = how->argv;
    return flow;
}

void os_flow_frame(os_flow *flow, os_frame_out *out)
{
    flow->shown = 0;
    while (!flow->over && !flow->shown) turn(flow);
    out->picture = flow->shown;
    out->place = OS_PLACE_UNKNOWN;           /* (the parts do not say where they are) */
    out->game = flow->other < 0 ? 0 : flow->other;
    out->code = flow->code;
    out->next = !flow->over ? OS_FRAME_ON : flow->other >= 0 ? OS_FRAME_GAME : OS_FRAME_END;
}

size_t os_flow_stack_used(const os_flow *flow)
{
    const size_t now = flow->loop ? os_coroutine_stack_used(flow->loop) : 0;
    return now > flow->stack_used ? now : flow->stack_used;
}

void os_flow_stop(os_flow *flow)
{
    if (!flow) return;
    if (getenv("OS_FLOWLOG")) { printf("flow: %zu bytes of stack used\n", os_flow_stack_used(flow)); fflush(stdout); }
    const int other = flow->other;
    part_gone(flow);                         /* (a part left in the middle is not unwound: what it held goes below) */
    os_keep_free(flow->begun_inputs);
    if (g_stated == flow) g_stated = NULL;
    os_keep_free(flow);
    g_flow = NULL;
    if (other < 0) res_started();            /* an orderly end: the mark of a start in high resolution does not stay
                                                (a part that hands over has seen to it, as between two parts) */
    glide_close();
    snd_close();
    os_state_restore();
}
