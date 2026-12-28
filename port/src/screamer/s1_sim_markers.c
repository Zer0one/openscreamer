/*
 * s1_sim_markers.c - the lap's markers and the gates of the slalom.  Laps, the countdown and
 * its bonus, the bends' commentary.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/sound.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_attack.h"
#include "screamer/s1_race_link.h"
#include "screamer/s1_replay.h"
#include "screamer/s1_save.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_markers.h"
#include "screamer/s1_sim_props.h"
#include "screamer/s1_sound.h"
#include "engine/state.h"

static int paid;                /* cone carnage: props that have had their second */
s1_marker g_mark[S1_MARKERS_MAX];
int    g_nmark, g_mark_at, g_mark_seen[S1_MARKERS_MAX], g_mark_count;
struct gate g_gate[S1_GATES_MAX];
int    g_ngate, g_gates_done;

static float s1_line_bonus(void)                    /* 0x195fc */
{
    return (g_mode & (S1_MODE_CONES | S1_MODE_SLALOM)) ? g_carnage_time : g_bonus_time;
}

void s1_gates_load(const char *data, int track)
{
    char file[600];
    snprintf(file, sizeof file, "%s/MAP%dSLA.MRK", data, track);
    FILE *f = fopen(file, "rb");
    g_ngate = 0;
    if (!f) return;
    int32_t n = 0, r[8];
    if (fread(&n, 4, 1, f) == 1)
        for (int i = 0; i < n && i < S1_GATES_MAX; i++) {
            if (fread(r, 4, 8, f) != 8) break;
            g_gate[g_ngate].radius = (float)r[0];
            if (getenv("OS_GATEWIDE")) g_gate[g_ngate].radius *= 2.0f;      /* testing: the robot does not slalom */
            g_gate[g_ngate].seconds = (float)r[4];
            g_gate[g_ngate].x = (float)r[5];
            g_gate[g_ngate].y = (float)r[7];
            g_gate[g_ngate].done = 0;
            g_ngate++;
        }
    fclose(f);
    printf("slalom: %d gates\n", g_ngate);
}

void s1_markers_load(const char *file)
{
    g_nmark = 0;
    FILE *f = fopen(file, "rb");
    if (!f) { fprintf(stderr, "note: no markers at %s\n", file); return; }
    int32_t n = 0;
    if (fread(&n, 4, 1, f) == 1 && n > 0 && n <= S1_MARKERS_MAX)
        for (int i = 0; i < n; i++) {
            int32_t rec[8];
            float fl[8];
            if (fread(rec, 4, 8, f) != 8) break;
            memcpy(fl, rec, sizeof fl);
            s1_marker *m = &g_mark[g_nmark++];
            m->radius = (float)rec[0];
            m->kind   = rec[1];
            m->slip   = fl[3];
            m->pace   = fl[2];
            m->flags  = rec[4];
            m->x      = (float)rec[5];
            m->y      = (float)rec[7];
        }
    fclose(f);
    printf("markers: %d", g_nmark);
    for (int i = 0; i < g_nmark; i++) printf("%s%.2f", i ? ", " : "  slip ", g_mark[i].slip);
    printf("\n");
}

/*
 * HOW FAR A CAR HAS GOT (0x1820c's last lines for the player, 0x1db84's for an
 * opponent): laps x 100 + the number of the marker last reached + how far
 * past it the car is, as its distance from that marker over the distance
 * from that marker to the next (both cut to whole twentieths of a unit).
 * The running order (0x20418), the opponents' catch-up and "lapped" all go
 * by this number.
 */
static float s1_twentieths(double x, double y)
{
    x *= 0.05; y *= 0.05;
    return (float)(int)sqrt(x * x + y * y);
}

float s1_marker_progress(int at, int laps, float x, float y)
{
    if (!g_nmark) return 0.0f;
    const s1_marker *a = &g_mark[at], *b = &g_mark[(at + 1) % g_nmark];
    const float span = s1_twentieths((double)b->x - a->x, (double)b->y - a->y);
    const float gone = s1_twentieths((double)x - a->x, (double)y - a->y);
    const float part = span ? (float)((double)gone / span) : 0.0f;
    return (float)((double)(at + laps * 100) + part);
}

/* is a car at this marker?  (whole units: 0x1820c, 0x1db84) */
int s1_marker_holds(const s1_marker *m, float x, float y)
{
    const double dx = (double)x - m->x, dy = (double)y - m->y;
    return fabs(dx) < m->radius && fabs(dy) < m->radius && (int)sqrt(dx * dx + dy * dy) <= (int)m->radius;
}

void s1_markers_reset(void)
{
    memset(g_mark_seen, 0, sizeof g_mark_seen);
    g_progress = 0.0f;
    g_mark_at = 0;
    g_mark_count = 0;
    g_lap_time = 0.0f;
}

/* 0x1820c + 0x19490, once per physics step */
void s1_markers_step(s1_car_state *c)
{
    if (g_race_on && !g_finished) {
        if (g_clock_on) { g_lap_time += S1_DRIVE_DT; g_total_time += S1_DRIVE_DT; }
        if (!(g_cheat & 4)) g_timer -= S1_DRIVE_DT;                 /* 0x18ad0 */
        g_time_out = (g_timer < 0.0f);
        if (g_time_out) g_timer = 0.0f;
    }
    if (g_race_on && g_mode == S1_MODE_CONES) {                 /* 0x18b50 */
        if (s1_props_hit() < paid) paid = 0;
        if (paid < s1_props_hit()) {
            g_timer += 1.0f; paid = s1_props_hit();
            if (getenv("OS_MODELOG")) printf("prop %d of %d down: +1 s, %.1f left\n", paid, s1_props_total(), g_timer);
        }
    }
    if (g_race_on && g_mode == S1_MODE_SLALOM)                  /* 0x18b98 */
        for (int i = 0; i < g_ngate; i++) {
            float dx = c->x - g_gate[i].x, dy = c->y - g_gate[i].y, rad = g_gate[i].radius;
            if (fabsf(dx) >= rad || fabsf(dy) >= rad || sqrtf(dx * dx + dy * dy) > rad) continue;
            if (!g_gate[i].done) {
                g_gate[i].done = 1;
                g_gates_done++;
                g_timer += g_gate[i].seconds;
                snd_play(SND_DOOR);
                if (getenv("OS_MODELOG")) printf("gate %d of %d: +%.0f s, %.1f left\n", i, g_ngate, g_gate[i].seconds, g_timer);
            }
            break;
        }
    if (g_nmark == 0) return;
    for (int k = -1; k <= 1; k++) {
        int i = ((g_mark_at + k) % g_nmark + g_nmark) % g_nmark;
        const s1_marker *m = &g_mark[i];
        if (!s1_marker_holds(m, c->x, c->y)) continue;
        g_mark_at = i;
        c->surface = m->slip;
        if (i == 0 && !g_clock_on && g_race_on) {             /* the start: clocks on */
            g_clock_on = 1;
            g_lap_time = 0.0f;
            g_timer = g_timer / 5.0f + s1_line_bonus();
            s1_comment_rearm(22);
        } else if (i == 0 && g_mark_count >= g_nmark - 1) {   /* across the line */
            if (g_laps + 1 >= g_total_laps) {
                g_finished = 1;
                /* 0x23fbc / 0x23f68 */
                if (g_mode == S1_MODE_CONES)  g_perfect = s1_props_total() == s1_props_hit();
                if (g_mode == S1_MODE_SLALOM) g_perfect = g_ngate == g_gates_done && s1_props_hit() == 0;
                s1_attack_finish();
            }
            else if (!g_finished) { g_timer = g_timer / 5.0f + s1_line_bonus(); s1_comment_rearm(22); }
            g_laps++;
            g_last_lap = g_lap_time;
            {
                /* 0x19668: "new lap record" for a best lap, then the lap call:
                   recording 2 going into the last lap, else 1 after a best lap, else 0 */
                int best = (g_best_lap == 0.0f || g_last_lap < g_best_lap);
                /* 0x196ea: a lap under the RECORD (0x1d268) -- the record on
                   the screen changes and "new lap record" is said */
                if (g_last_lap < g_record_lap) {
                    g_record_lap = g_record_shown = g_last_lap;
                    s1_comment(7, 3, 0.2f);
                }
                if (!g_finished) s1_comment(5, g_laps + 1 == g_total_laps ? 2 : best ? 1 : 0, 0.0f);
            }
            if (g_best_lap == 0.0f || g_last_lap < g_best_lap) g_best_lap = g_last_lap;
            if (g_finished && !g_replay) {       /* 0x20eb8: the race's total and best lap are handed back */
                g_record_lap = g_record_shown = g_best_lap;
                if (g_mode == 1 && !s1_race_linked()) {
                    g_res_lap = g_best_lap; g_res_total = g_total_time;
                    g_res_laps = g_total_laps; g_res_pending = 1;
                }
            }
            printf("lap %d: %.2f s\n", g_laps, g_last_lap);
            fflush(stdout);
            memset(g_mark_seen, 0, sizeof g_mark_seen);
            g_mark_count = 0;
            g_lap_time = 0.0f;
        }
        if (i != 0 && !g_mark_seen[i]) {
            g_mark_seen[i] = 1; g_mark_count++;
            /* a CHECKPOINT: any other marker with flag 2 (tracks 2-6 have one
               to three of them) gives the bonus as well */
            if ((m->flags & 2) && g_clock_on && !g_finished) {
                /* 0x19490: the checkpoint call goes by the time that was left:
                   under 3 s recording 2, up to 15 s recording 0, more recording 1 */
                s1_comment(4, g_timer < 3.0f ? 2 : g_timer <= 15.0f ? 0 : 1, 0.0f);
                g_timer = g_timer / 5.0f + s1_line_bonus();
                s1_comment_rearm(22);
            }
        }
    }
    /* 0x19490's last lines: only once the marker it is at has been passed
       properly (the line itself: once the clocks run) */
    if (g_mark_at == 0 ? g_clock_on : g_mark_seen[g_mark_at])
        g_progress = s1_marker_progress(g_mark_at, g_laps, c->x, c->y);
}

/* THE MARKERS' AND GATES' STATE (engine/state.h): which have been passed.  The markers
   themselves are the track's files. */
void s1_markers_state_list(os_state *io)
{
    os_state_var(io, g_nmark); os_state_var(io, g_mark_at); os_state_var(io, g_mark_seen); os_state_var(io, g_mark_count);
    os_state_var(io, g_gate); os_state_var(io, g_ngate); os_state_var(io, g_gates_done);
    os_state_var(io, paid);
}
