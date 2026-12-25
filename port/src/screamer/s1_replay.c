/*
 * s1_replay.c - Screamer's replay.  The controls of a race, written and read.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "host/port.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_order.h"
#include "screamer/s1_replay.h"
#include "screamer/s1_sim_player.h"
#include "engine/state.h"

int    g_replay, g_replay_seen, g_dialog, g_rpl_n, g_rpl_at;
float  g_end_clock, g_rpl_stray;
int g_reset_key;
s1_replay_step *g_rec;
int g_rpl_file;                           /* this run only plays a file back */

int s1_replay_write(const char *file, int track)
{
    if (!g_rec || g_rpl_n <= 0) return 0;
    mkdir(os_path("openscreamer.replays"), 0755);
    FILE *f = fopen(file, "wb");
    if (!f) return 0;
    s1_replay_head h = { S1_REPLAY_MARK, track, g_reverse, g_spec_now, g_total_laps,
                      s1_race_order_now()->difficulty, g_cheat, g_rpl_n };
    int ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(g_rec, sizeof *g_rec, (size_t)g_rpl_n, f) == (size_t)g_rpl_n;
    fclose(f);
    if (!ok) remove(os_path(file));
    return ok;
}

s1_replay_state s1_replay_head_read(const char *file, s1_replay_head *h)
{
    FILE *f = fopen(file, "rb");
    if (!f) return S1_REPLAY_NONE;
    int ok = fread(h, sizeof *h, 1, f) == 1;
    fclose(f);
    if (!ok || memcmp(h->magic, S1_REPLAY_MARK, 5)) return S1_REPLAY_NONE;
    if (memcmp(h->magic, S1_REPLAY_MARK, 8)) return S1_REPLAY_OLD;
    return h->steps > 0 && h->steps <= S1_REPLAY_MAX && h->track >= 1 && h->track <= 6 ? S1_REPLAY_GOOD : S1_REPLAY_NONE;
}

int s1_replay_read(const char *file)
{
    s1_replay_head h;
    if (s1_replay_head_read(file, &h) != S1_REPLAY_GOOD) return 0;
    FILE *f = fopen(file, "rb");
    if (!f) return 0;
    if (!g_rec) g_rec = calloc(S1_REPLAY_MAX, sizeof *g_rec);
    fseek(f, (long)sizeof h, SEEK_SET);
    int ok = fread(g_rec, sizeof *g_rec, (size_t)h.steps, f) == (size_t)h.steps;
    fclose(f);
    if (ok) g_rpl_n = h.steps;
    return ok;
}

/* THE REPLAY'S STATE (engine/state.h): the race's controls as recorded so far (all of the
   record, so that a state's size does not change with the race's length), and where a replay
   is in them. */
void s1_replay_state_list(os_state *io)
{
    int32_t have = g_rec != NULL;
    os_state_var(io, g_replay); os_state_var(io, g_replay_seen); os_state_var(io, g_dialog);
    os_state_var(io, g_rpl_n); os_state_var(io, g_rpl_at);
    os_state_var(io, g_end_clock); os_state_var(io, g_rpl_stray); os_state_var(io, g_reset_key); os_state_var(io, g_rpl_file);
    os_state_number(io, &have);
    if (os_state_reading(io) && have && !g_rec) g_rec = calloc(S1_REPLAY_MAX, sizeof *g_rec);
    if (os_state_reading(io) && !have && g_rec) memset(g_rec, 0, S1_REPLAY_MAX * sizeof *g_rec);
    os_state_block(io, have ? g_rec : NULL, S1_REPLAY_MAX * sizeof *g_rec);
}
