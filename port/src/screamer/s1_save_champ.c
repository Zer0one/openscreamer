/*
 * s1_save_champ.c - Screamer's championship.  Its stages, points and leagues, and its file.
 */

#include <stdio.h>
#include <string.h>

#include "host/port.h"
#include "common/text.h"
#include "screamer/s1_save.h"
#include "screamer/s1_save_champ.h"
#include "engine/state.h"

s1_champ_state g_ch;
char g_champ_text[96][40];
int  g_champ_block[32], g_champ_blocks;

s1_champ_stage s1_champ_stage_at(int s)
{
    s1_champ_stage st = { 2, 0, 0, 19, 0, 4, 2, 0 };                 /* 52: lost */
    if (s == 51) { st.text = 18; st.pic = 6; return st; }
    if (s < 0 || s >= 52) return st;
    int L = s / 13, i = s % 13;
    st.league = L; st.race = i / 2; st.need = 42 + 4 * L; st.next = s + 1; st.font = 3;
    if (i == 12) {
        static const int pic[3] = { 0, 1, 7 };
        st.kind = 1; st.text = 14 + L; st.pic = pic[L % 3]; st.font = 2;
    } else if (!(i & 1)) {
        st.kind = 0; st.text = i == 0 ? 10 + L : 17; st.pic = i == 0 ? L : 5;
    } else {
        st.kind = 3; st.text = 6 + L; st.pic = L;
        if (i == 11 && L == 3) st.next = 51;
    }
    return st;
}

void s1_champ_save(void)
{
    FILE *f = fopen("openscreamer.champ", "w");
    if (!f) return;
    fprintf(f, "%d %d %d %d\n", g_ch.stage, g_ch.prev, g_ch.car, g_ch.failed);
    for (int i = 0; i < 6; i++) fprintf(f, "%d %d %f\n", g_ch.pos[i], g_ch.pts[i], g_ch.time[i]);
    fclose(f);
}

void s1_champ_new(void)
{
    memset(&g_ch, 0, sizeof g_ch);
    for (int i = 0; i < 6; i++) g_ch.pos[i] = -1;
}

int s1_champ_load(void)
{
    s1_champ_new();
    FILE *f = fopen("openscreamer.champ", "r");
    if (!f) return 0;
    int ok = fscanf(f, "%d %d %d %d", &g_ch.stage, &g_ch.prev, &g_ch.car, &g_ch.failed) == 4;
    for (int i = 0; ok && i < 6; i++) ok = fscanf(f, "%d %d %f", &g_ch.pos[i], &g_ch.pts[i], &g_ch.time[i]) == 3;
    fclose(f);
    if (!ok || g_ch.stage < 0 || g_ch.stage > 52 || g_ch.prev < 0 || g_ch.prev > 52) { s1_champ_new(); return 0; }
    return 1;
}

/* 0x29acc: the race is over -- position 1.., its total time, out of time or not */
void s1_champ_result(int pos, float time, int timeover)
{
    s1_champ_stage st = s1_champ_stage_at(g_ch.stage);
    if (st.kind != 0) return;
    static const int points[4] = { 0, 9, 7, 5 };
    g_ch.failed = timeover ? 1 : 0;
    g_ch.pos[st.race] = pos;
    g_ch.time[st.race] = time;
    g_ch.pts[st.race] = (pos >= 1 && pos <= 3) ? points[pos] : 0;
    int reach = 0;
    for (int i = 0; i <= st.race; i++) reach += g_ch.pts[i];
    reach += 9 * (5 - st.race);
    g_ch.stage++;
    if (reach < s1_champ_stage_at(g_ch.stage).need) g_ch.failed = 2;
    s1_champ_save();
}

int s1_champ_total(void)
{
    int t = 0;
    for (int i = 0; i < 6; i++)
        if (g_ch.pos[i] != -1 && !(g_ch.failed == 1 && s1_champ_stage_at(g_ch.stage).race == i)) t += g_ch.pts[i];
    return t;
}

/* ENTER on a stage.  Returns 1 = start the stage's race, 2 = back to the main menu, 0 = next screen */
int s1_champ_enter(void)
{
    s1_champ_stage st = s1_champ_stage_at(g_ch.stage);
    int ret = 0;
    if (st.kind == 0) return 1;
    if (st.kind == 3) {                                           /* 0x292c8 */
        int pos = g_ch.pos[st.race], fail = 0;
        if (pos > 3 || pos < 1 || g_ch.failed) fail = 1;
        else if (st.league < 3 || pos == 1) {
            if (st.race != 5) { g_ch.prev = g_ch.stage; g_ch.stage = st.next; }
            else if (st.need <= s1_champ_total()) {
                g_ch.stage = st.next; g_ch.prev = g_ch.stage;
                for (int i = 0; i < 6; i++) g_ch.pos[i] = -1;
            } else fail = 1;
        } else fail = 1;
        if (fail) { g_ch.prev = g_ch.stage - 1; g_ch.stage = 52; }
    } else if (st.kind == 1) {                                    /* 0x290a5: the league is won */
        if (g_save.level < st.league + 1) { g_save.level = st.league + 1; s1_save_write(); }   /* one more track */
        g_ch.prev = g_ch.stage; g_ch.stage = st.next;
    } else {
        if (g_ch.stage == 51) {                                   /* 0x29141: everything won */
            g_save.bullet = 1; g_save.level = 9; s1_save_write();
        }
        ret = 2;
    }
    s1_champ_save();
    return ret;
}

void s1_champ_texts(void)
{
    int n = text_lines("build/dec/LOCAL/CHAMP.TXT", g_champ_text, 96);
    g_champ_blocks = 0;
    g_champ_block[0] = 0;
    for (int i = 0; i < n && g_champ_blocks < 30; i++)
        if (g_champ_text[i][0] == '#') g_champ_block[++g_champ_blocks] = i + 1;
}

/* THE CHAMPIONSHIP'S STATE (engine/state.h): its file as the game holds it in memory. */
void s1_champ_state_list(os_state *io)
{
    os_state_var(io, g_ch);
}
