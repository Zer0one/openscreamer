/*
 * s1_save.c - Screamer's records, the name and the kept replays as files.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "screamer/s1_replay.h"
#include "screamer/s1_save.h"
#include "engine/state.h"

struct save g_save;
float g_record_lap, g_record_shown;      /* 0x1d268 and the text at 0x1f88 */
float g_res_lap, g_res_total;            /* a finished race waiting to be entered */
int   g_res_pending, g_res_laps;

void s1_save_load(void)
{
    memset(&g_save, 0, sizeof g_save);
    strcpy(g_save.name, "GRA");
    for (int t = 0; t < 6; t++)
        for (int i = 0; i < 5; i++) {
            g_save.t[t].lap[i] = 180.0f; g_save.t[t].total[i] = 900.0f;
            strcpy(g_save.t[t].lap_name[i], "GRA"); strcpy(g_save.t[t].total_name[i], "GRA");
        }
    FILE *f = fopen("openscreamer.records", "r");
    if (!f) return;
    char name[8], line[128];
    int level, seen, bullet;
    if (fgets(line, sizeof line, f) && sscanf(line, "%3s %d %d %d %d", name, &level, &seen, &bullet, &g_save.intro) >= 4) {
        g_save.intro = (g_save.intro % 6 + 6) % 6;
        snprintf(g_save.name, sizeof g_save.name, "%.3s", name);
        g_save.level = level; g_save.seen = seen; g_save.bullet = bullet;
        for (int t = 0; t < 6; t++)
            for (int i = 0; i < 5; i++) {
                float lap, total; char ln[8], tn[8];
                int rpl = 0;                     /* the fifth number came later: older files have four */
                if (!fgets(line, sizeof line, f) ||
                    sscanf(line, "%f %3s %f %3s %d", &lap, ln, &total, tn, &rpl) < 4) { fclose(f); return; }
                g_save.t[t].lap[i] = lap; g_save.t[t].total[i] = total; g_save.t[t].rpl[i] = rpl;
                snprintf(g_save.t[t].lap_name[i], 4, "%.3s", ln);
                snprintf(g_save.t[t].total_name[i], 4, "%.3s", tn);
            }
    }
    fclose(f);
}

void s1_save_write(void)
{
    FILE *f = fopen("openscreamer.records", "w");
    if (!f) return;
    fprintf(f, "%s %d %d %d %d\n", g_save.name, g_save.level, g_save.seen, g_save.bullet, g_save.intro);
    for (int t = 0; t < 6; t++)
        for (int i = 0; i < 5; i++)
            fprintf(f, "%.4f %s %.4f %s %d\n", g_save.t[t].lap[i], g_save.t[t].lap_name[i],
                    g_save.t[t].total[i], g_save.t[t].total_name[i], g_save.t[t].rpl[i]);
    fclose(f);
}

static int s1_record_put(float *time, char name[][4], int *rpl, float value)       /* 0x2e5e4 */
{
    int at = 0;
    while (at < 5 && !(value <= time[at])) at++;
    if (at >= 5) return -1;
    for (int i = 3; i >= at; i--) {
        time[i + 1] = time[i]; memcpy(name[i + 1], name[i], 4);
        if (rpl) rpl[i + 1] = rpl[i];
    }
    time[at] = value;
    if (rpl) rpl[at] = 0;
    snprintf(name[at], 4, "%.3s", g_save.name);
    return at;
}
void s1_replay_name(char *file, size_t n, int track, int number)
{
    snprintf(file, n, "openscreamer.replays/replay%d%d.rpl", track, number);
}

void s1_records_enter(int track)
{
    if (!g_res_pending || track < 1 || track > 6) return;
    g_res_pending = 0;
    s1_save_load();                                 /* the menu may have changed the name since */
    s1_track_records *r = &g_save.t[track - 1];
    s1_record_put(r->lap, r->lap_name, NULL, g_res_lap);
    if (g_res_laps == 3) {
        int at = s1_record_put(r->total, r->total_name, r->rpl, g_res_total);
        /* 0x2e9bd: a record total keeps its replay.  It gets the lowest number
           no other total of the track has (the game renames TEMP.RPL to
           REPLAY<track><number>.RPL), shown as an "R" beside the time */
        if (at >= 0) {
            int number = 1;
            for (int i = 0; i < 5; i++)
                if (r->rpl[i] == number) { number++; i = -1; }
            char file[128];
            s1_replay_name(file, sizeof file, track, number);
            if (s1_replay_write(file, track)) r->rpl[at] = number;
        }
    }
    s1_save_write();
}

/* THE RECORDS' STATE (engine/state.h): the file as the game holds it in memory -- the name, what
   is open, the tables -- and a finished race's times that wait to be entered.  A state that is
   loaded puts these back as they were; the file itself changes when the game next writes it. */
void s1_save_state_list(os_state *io)
{
    os_state_var(io, g_save);
    os_state_var(io, g_record_lap); os_state_var(io, g_record_shown);
    os_state_var(io, g_res_lap); os_state_var(io, g_res_total);
    os_state_var(io, g_res_pending); os_state_var(io, g_res_laps);
}
