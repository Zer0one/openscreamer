/*
 * launcher_controls.c - the launcher's CONTROLS page: the six driving controls of the two
 * players, on the keyboard and on a game controller, and which controller is whose.
 *
 * One page for the three games.  A control that has not been touched shows what the original has
 * for it, read from each game's own CONTROLS.CFG; the games go on using that.  What is chosen
 * goes into launcher.controls (host/control_choice.c), which the host reads when a game begins.
 * Screamer has one player: the second's page is for Screamer 2 and Rally.
 */

#include <stdio.h>
#include <string.h>

#include "common/sound.h"
#include "engine/content_profile.h"
#include "host/controls.h"
#include "host/port.h"
#include "launcher/launcher_controls.h"

enum { ROW_PLAYER, ROW_FIRST, ROW_LAST = ROW_FIRST + OS_CONTROLS - 1, ROW_CONTROLLER, ROW_ORIGINAL, ROW_BACK };
enum { WHOLE_LINE, COLUMN_KEY, COLUMN_PAD };
enum { TEXT = 99, GAMES = 3 };          /* (its ten lines come after those of the other pages) */

s1_menu_item g_page_launch_controls[LAUNCH_CONTROLS_LINES] = {
    {TEXT,1,NULL,0},{TEXT+1,1,NULL,0},{TEXT+2,1,NULL,0},{TEXT+3,1,NULL,0},{TEXT+4,1,NULL,0},
    {TEXT+5,1,NULL,0},{TEXT+6,1,NULL,0},{TEXT+7,1,NULL,0},{TEXT+8,1,NULL,0},{TEXT+9,1,NULL,0}
};

static const char *const g_control[OS_CONTROLS] = { "ACCELERATE", "BRAKE", "LEFT", "RIGHT", "GEAR UP", "GEAR DOWN" };
static const char *const g_game[GAMES] = { "SCREAMER", "SCREAMER 2", "SCREAMER RALLY" };

static control_choice g_choice;
static int g_own[GAMES][OS_PLAYERS][OS_CONTROLS][2];    /* each game's own keys, by their places */
static int g_there[GAMES];
static int g_player, g_column = COLUMN_KEY, g_waiting;
static char g_note[64];                                 /* what the last key did, until the next one */

/* is there such a player in a game that is here */
static int game_has(int game, int player) { return g_there[game] && !(player == 1 && game + 1 == OS_GAME_SCREAMER); }

static int own_key(int player, int control, int place)
{
    int games = 0, with = 0;
    for (int g = 0; g < GAMES; g++) {
        if (!game_has(g, player)) continue;
        games++;
        with += g_own[g][player][control][0] == place || g_own[g][player][control][1] == place;
    }
    return !with ? 0 : with == games ? 2 : 1;
}

static int own_pad(int player, int control, int input)
{
    (void)player;
    return controls_original_pad(control, input);
}

/* a game's own key: "CTRL" when either of the two does it */
static void own_label(int game, int player, int control, char label[8])
{
    const int *place = g_own[game][player][control];
    if (!place[0]) strcpy(label, "DOS PAD");            /* (its CONTROLS.CFG has a joystick there) */
    else if (place[0] == OS_KEY_LCTRL && place[1]) strcpy(label, "CTRL");
    else if (place[0] == OS_KEY_LALT && place[1]) strcpy(label, "ALT");
    else controls_key_label(place[0], label);
}

/* the games' own keys for a control, each once with the first game that has it and how many
   have it; the answer: how many keys */
static int own_labels(int player, int control, char label[GAMES][8], int game[GAMES], int games[GAMES])
{
    int n = 0;
    for (int g = 0; g < GAMES; g++) {
        char one[8];
        int k = 0;
        if (!game_has(g, player)) continue;
        own_label(g, player, control, one);
        while (k < n && strcmp(label[k], one)) k++;
        if (k == n) { strcpy(label[n++], one); game[k] = g; games[k] = 0; }
        games[k]++;
    }
    return n;
}

static void key_cell(int value, char cell[8])
{
    char label[GAMES][8];
    int game[GAMES], games[GAMES];
    if (value > 0) { controls_key_label(value, cell); return; }
    const int n = own_labels(CHOICE_PLAYER_OF(value), CHOICE_CONTROL_OF(value), label, game, games);
    snprintf(cell, 8, "%s", n ? label[0] : "-");
    if (n < 2) return;
    /* the games do not agree: the first letters of two of them, and all of it under the page */
    int at = 0;
    for (int k = 0; k < 2; k++) {
        if (k) cell[at++] = '/';
        for (int i = 0, some = 0; label[k][i] && some < 3; i++) if (label[k][i] != ' ') { cell[at++] = label[k][i]; some++; }
    }
    cell[at] = 0;
}

static const char *pad_cell(int value)
{
    static const char *const own[OS_CONTROLS] = { "RT/A", "LT/B", "STK/PAD", "STK/PAD", "RB", "LB" };
    return value > 0 ? choice_pad_name(value) : own[CHOICE_CONTROL_OF(value)];
}

/* a controller's name in the page's letters */
static void device_label(char *out, int size, const char *name)
{
    int at = 0;
    for (; *name && at < size - 1; name++) {
        const unsigned char c = (unsigned char)*name;
        if (c >= 0x80 && c < 0xc0) continue;            /* (the rest of a letter that is not ASCII) */
        out[at++] = (char)(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c >= ' ' && c < 0x60 ? c : '?');
    }
    out[at] = 0;
}

static void controls_text(void)
{
    char (*line)[40] = &g_menu_text[TEXT];
    const int p = g_player;
    snprintf(line[ROW_PLAYER], 40, "PLAYER %-4d%-8s%-7s", p + 1, "KEY", "PAD");
    for (int i = 0; i < OS_CONTROLS; i++) {
        char key[8];
        key_cell(g_choice.key[p][i], key);
        const char *pad = pad_cell(g_choice.pad[p][i]);
        if (g_waiting == ROW_FIRST + i) { if (g_column == COLUMN_KEY) strcpy(key, "PRESS"); else pad = "PRESS"; }
        snprintf(line[ROW_FIRST + i], 40, "%-11s%-8s%-7s", g_control[i], key, pad);
    }
    char name[LAUNCH_CONTROLS_WIDE - LAUNCH_KEY_AT + 1];
    device_label(name, sizeof name, g_choice.which[p] == CHOICE_PAD_AUTOMATIC ? "AUTOMATIC" : g_choice.which[p] == CHOICE_PAD_NONE ? "NONE" : g_choice.device[p].name);
    snprintf(line[ROW_CONTROLLER], 40, "%-11s%-15s", "CONTROLLER", name);
    strcpy(line[ROW_ORIGINAL], "ORIGINAL CONTROLS");
    strcpy(line[ROW_BACK], "BACK");
}

static void keep(void)
{
    char path[1100];
    snprintf(path, sizeof path, "%s/launcher.controls", os_home_dir());
    if (!choice_save(&g_choice, path)) { perror(path); strcpy(g_note, "THE CHOICE COULD NOT BE SAVED"); }
}

void launcher_controls_open(void)
{
    char path[1100];
    for (int g = 0; g < GAMES; g++) {
        g_there[g] = os_game_available(g + 1);
        for (int p = 0; p < OS_PLAYERS; p++)
            for (int i = 0; i < OS_CONTROLS; i++) {
                memset(g_own[g][p][i], 0, sizeof g_own[g][p][i]);
                if (game_has(g, p)) controls_original_key(g + 1, p, i, g_own[g][p][i]);
            }
    }
    snprintf(path, sizeof path, "%s/launcher.controls", os_home_dir());
    choice_load(&g_choice, path);
    g_player = 0; g_column = COLUMN_KEY; g_waiting = 0; g_note[0] = 0;
    controls_text();
}

static void wait_for(int row)
{
    g_waiting = row;
    g_note[0] = 0;
    controls_capture(row != 0);
}

static void chosen(int code)
{
    const int pads = g_column == COLUMN_PAD, control = g_waiting - ROW_FIRST;
    char name[8] = "";
    if (pads) snprintf(name, sizeof name, "%s", choice_pad_name(code));
    else if (code && choice_key_name(code)) controls_key_label(code, name);
    if (!name[0]) { strcpy(g_note, "NOT THIS KEY - PRESS ANOTHER"); return; }
    if (pads ? choice_pad_reserved(code) : choice_key_reserved(code)) {
        snprintf(g_note, sizeof g_note, "%s IS TAKEN - PRESS ANOTHER", name);
        return;
    }
    const int other = choice_set(&g_choice, pads, g_player, control, code, pads ? own_pad : own_key);
    wait_for(0);
    if (other >= 0) {
        const int p = other / OS_CONTROLS;
        snprintf(g_note, sizeof g_note, "%s%s - SWAPPED", p == g_player ? "" : p ? "PLAYER 2 " : "PLAYER 1 ", g_control[other % OS_CONTROLS]);
    }
    snd_play(2);
    keep();
}

/* the next controller for this player: automatic, each one there is, the one he has if it is
   away, none, and round again */
static void next_controller(int step)
{
    control_device d[CHOICE_DEVICES + 1];
    const int p = g_player;
    int n = 0, at = -1;
    const int there = controls_devices(d);
    for (int i = 0; i < there; i++) {                    /* (two of a kind that cannot be told apart are one line) */
        int k = 0;
        while (k < n && (strcmp(d[k].kind, d[i].kind) || strcmp(d[k].serial, d[i].serial))) k++;
        if (k == n) d[n++] = d[i];
    }
    if (g_choice.which[p] == CHOICE_PAD_GIVEN) {
        for (int i = 0; i < n; i++) if (!strcmp(d[i].kind, g_choice.device[p].kind) && !strcmp(d[i].serial, g_choice.device[p].serial)) at = i;
        if (at < 0) { at = n; d[n++] = g_choice.device[p]; }
    }
    /* 0 automatic, 1 .. n the controllers, n + 1 none */
    int now = g_choice.which[p] == CHOICE_PAD_AUTOMATIC ? 0 : g_choice.which[p] == CHOICE_PAD_NONE ? n + 1 : at + 1;
    now = (now + step + n + 2) % (n + 2);
    memset(&g_choice.device[p], 0, sizeof g_choice.device[p]);
    g_choice.which[p] = now == 0 ? CHOICE_PAD_AUTOMATIC : now == n + 1 ? CHOICE_PAD_NONE : CHOICE_PAD_GIVEN;
    if (now > 0 && now <= n) {
        g_choice.device[p] = d[now - 1];
        for (int q = 0; q < OS_PLAYERS; q++)             /* the very same one cannot be the other player's too */
            if (q != p && g_choice.which[q] == CHOICE_PAD_GIVEN && d[now - 1].serial[0]
                && !strcmp(g_choice.device[q].kind, d[now - 1].kind) && !strcmp(g_choice.device[q].serial, d[now - 1].serial)) {
                g_choice.which[q] = CHOICE_PAD_AUTOMATIC;
                memset(&g_choice.device[q], 0, sizeof g_choice.device[q]);
                snprintf(g_note, sizeof g_note, "PLAYER %d - NOW AUTOMATIC", q + 1);
            }
    }
    keep();
}

/* ENTER on a line, or a click; 2: the page is left */
static int enter(int row)
{
    if (row == ROW_BACK) { snd_play(0); return 2; }
    snd_play(2);
    if (row == ROW_PLAYER) g_player = !g_player;
    else if (row <= ROW_LAST) wait_for(row);
    else if (row == ROW_CONTROLLER) next_controller(1);
    else { choice_reset(&g_choice); keep(); if (!g_note[0]) strcpy(g_note, "BOTH PLAYERS - AS THE ORIGINAL"); }
    return 1;
}

int launcher_controls_event(const os_event *ev, int *row)
{
    int answer = 1;
    if (ev->type != OS_EVENT_KEY_DOWN) return 0;
    if (g_waiting) {
        if (ev->repeat || ev->gui) return 1;
        if (ev->key == OS_KEY_ESCAPE) { wait_for(0); snd_play(0); }
        else if (g_column == COLUMN_KEY) chosen(ev->place ? ev->place : ev->key);
        controls_text();
        return 1;
    }
    const int cells = *row >= ROW_FIRST && *row <= ROW_LAST;
    switch (ev->key) {
    case OS_KEY_UP: case OS_KEY_DOWN: g_note[0] = 0; return 0;            /* (the menu's: from line to line) */
    case OS_KEY_LEFT: case OS_KEY_RIGHT:
        g_note[0] = 0;
        if (cells) { const int to = ev->key == OS_KEY_LEFT ? COLUMN_KEY : COLUMN_PAD; if (to != g_column) { g_column = to; snd_play(1); } }
        else if (*row == ROW_PLAYER) { g_player = !g_player; snd_play(2); }
        else if (*row == ROW_CONTROLLER) { next_controller(ev->key == OS_KEY_LEFT ? -1 : 1); snd_play(2); }
        break;
    case OS_KEY_RETURN: case OS_KEY_KP_ENTER: case OS_KEY_SPACE:
        if (ev->repeat) return 1;
        g_note[0] = 0;
        answer = enter(*row);
        break;
    default: return 0;
    }
    controls_text();
    return answer;
}

int launcher_controls_click(int row, int column)
{
    if (g_waiting) wait_for(0);
    g_note[0] = 0;
    int answer = 1;
    if (row >= ROW_FIRST && row <= ROW_LAST) {
        if (column >= LAUNCH_KEY_AT) { g_column = column < LAUNCH_PAD_AT ? COLUMN_KEY : COLUMN_PAD; answer = enter(row); }
    } else answer = enter(row);
    controls_text();
    return answer;
}

int launcher_controls_column(int row)
{
    return row >= ROW_FIRST && row <= ROW_LAST ? g_column : WHOLE_LINE;
}

void launcher_controls_step(void)
{
    const int input = g_waiting ? controls_captured() : 0;
    if (!input) return;
    if (input == OS_PAD_BACK) { wait_for(0); snd_play(0); }              /* (its ESC) */
    else if (g_column == COLUMN_PAD) chosen(input);
    controls_text();
}

const char *launcher_controls_hint(int row)
{
    static char text[128];
    if (g_note[0]) return g_note;
    if (g_waiting) return g_column == COLUMN_KEY ? "PRESS THE NEW KEY - ESC TO CANCEL" : "PRESS A BUTTON OR STICK - ESC TO CANCEL";
    if (row == ROW_PLAYER) return g_player ? "PLAYER 2 - SCREAMER 2 / RALLY" : "PLAYER 1 - ALL GAMES";
    if (row == ROW_CONTROLLER) {
        const control_device *d = &g_choice.device[g_player];
        if (g_choice.which[g_player] == CHOICE_PAD_NONE) return g_player ? "PLAYER 2 - NO CONTROLLER" : "PLAYER 1 - NO CONTROLLER";
        if (g_choice.which[g_player] == CHOICE_PAD_AUTOMATIC) return g_player ? "PLAYER 2 - THE SECOND CONTROLLER" : "PLAYER 1 - THE FIRST CONTROLLER";
        const int at = snprintf(text, sizeof text, "PLAYER %d - ", g_player + 1);
        device_label(text + at, 28, d->name);
        return text;
    }
    if (row == ROW_ORIGINAL) return "BOTH PLAYERS - AS THE ORIGINAL";
    if (row >= ROW_FIRST && row <= ROW_LAST) {
        const int v = g_choice.key[g_player][row - ROW_FIRST];
        char label[GAMES][8];
        int game[GAMES], games[GAMES];
        static const char *const change[OS_PLAYERS] = { "PLAYER 1 - ENTER TO CHANGE", "PLAYER 2 - ENTER TO CHANGE" };
        if (g_column == COLUMN_PAD) return change[g_player];
        const int n = v < 0 ? own_labels(CHOICE_PLAYER_OF(v), CHOICE_CONTROL_OF(v), label, game, games) : 0;
        if (n < 2) return change[g_player];
        if (n > 2) return g_player ? "PLAYER 2 - EACH GAME HAS ITS OWN KEY" : "PLAYER 1 - EACH GAME HAS ITS OWN KEY";
        snprintf(text, sizeof text, "%s: %s - %s: %s", games[0] > 1 ? "OTHERS" : g_game[game[0]], label[0],
                 games[1] > 1 ? "OTHERS" : g_game[game[1]], label[1]);
        return text;
    }
    return "";
}
