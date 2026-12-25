/*
 * control_choice.c - the controls chosen on the launcher's CONTROLS page: the table, the change
 * of places when a key is in use, whose controller is whose, and the file launcher.controls.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/keys.h"
#include "host/control_choice.h"
#include "host/message.h"

static const char *const g_word[OS_CONTROLS] = { "accelerate", "brake", "left", "right", "gear_up", "gear_down" };

static const struct { int place; const char *name; } g_key_name[] = {
    { OS_KEY_BACKSPACE, "BACKSP" }, { OS_KEY_TAB, "TAB" }, { OS_KEY_RETURN, "ENTER" }, { OS_KEY_PAUSE, "PAUSE" },
    { OS_KEY_ESCAPE, "ESC" }, { OS_KEY_SPACE, "SPACE" }, { OS_KEY_DELETE, "DELETE" },
    { OS_KEY_KP_0, "NUM 0" }, { OS_KEY_KP_1, "NUM 1" }, { OS_KEY_KP_2, "NUM 2" }, { OS_KEY_KP_3, "NUM 3" },
    { OS_KEY_KP_4, "NUM 4" }, { OS_KEY_KP_5, "NUM 5" }, { OS_KEY_KP_6, "NUM 6" }, { OS_KEY_KP_7, "NUM 7" },
    { OS_KEY_KP_8, "NUM 8" }, { OS_KEY_KP_9, "NUM 9" }, { OS_KEY_KP_PERIOD, "NUM ." }, { OS_KEY_KP_DIVIDE, "NUM /" },
    { OS_KEY_KP_MULTIPLY, "NUM *" }, { OS_KEY_KP_MINUS, "NUM -" }, { OS_KEY_KP_PLUS, "NUM +" },
    { OS_KEY_KP_ENTER, "NUM ENT" }, { OS_KEY_KP_EQUALS, "NUM =" },
    { OS_KEY_UP, "UP" }, { OS_KEY_DOWN, "DOWN" }, { OS_KEY_RIGHT, "RIGHT" }, { OS_KEY_LEFT, "LEFT" },
    { OS_KEY_INSERT, "INSERT" }, { OS_KEY_HOME, "HOME" }, { OS_KEY_END, "END" }, { OS_KEY_PAGEUP, "PAGE UP" },
    { OS_KEY_PAGEDOWN, "PAGE DN" }, { OS_KEY_CAPSLOCK, "CAPS" }, { OS_KEY_RSHIFT, "R SHIFT" }, { OS_KEY_LSHIFT, "L SHIFT" },
    { OS_KEY_RCTRL, "R CTRL" }, { OS_KEY_LCTRL, "L CTRL" }, { OS_KEY_RALT, "R ALT" }, { OS_KEY_LALT, "L ALT" },
    { OS_KEY_F1, "F1" }, { OS_KEY_F2, "F2" }, { OS_KEY_F3, "F3" }, { OS_KEY_F4, "F4" }, { OS_KEY_F5, "F5" }, { OS_KEY_F6, "F6" },
    { OS_KEY_F7, "F7" }, { OS_KEY_F8, "F8" }, { OS_KEY_F9, "F9" }, { OS_KEY_F10, "F10" }, { OS_KEY_F11, "F11" }, { OS_KEY_F12, "F12" },
};
#define KEY_NAMES ((int)(sizeof g_key_name / sizeof *g_key_name))

static const char *const g_pad_name[OS_PAD_INPUTS] = {
    [OS_PAD_A] = "A", [OS_PAD_B] = "B", [OS_PAD_X] = "X", [OS_PAD_Y] = "Y", [OS_PAD_BACK] = "BACK", [OS_PAD_GUIDE] = "GUIDE",
    [OS_PAD_START] = "START", [OS_PAD_L3] = "L3", [OS_PAD_R3] = "R3", [OS_PAD_LB] = "LB", [OS_PAD_RB] = "RB",
    [OS_PAD_UP] = "PAD UP", [OS_PAD_DOWN] = "PAD DN", [OS_PAD_LEFT] = "PAD LF", [OS_PAD_RIGHT] = "PAD RT",
    [OS_PAD_LT] = "LT", [OS_PAD_RT] = "RT",
    [OS_PAD_LS_LEFT] = "L-STK L", [OS_PAD_LS_RIGHT] = "L-STK R", [OS_PAD_LS_UP] = "L-STK U", [OS_PAD_LS_DOWN] = "L-STK D",
    [OS_PAD_RS_LEFT] = "R-STK L", [OS_PAD_RS_RIGHT] = "R-STK R", [OS_PAD_RS_UP] = "R-STK U", [OS_PAD_RS_DOWN] = "R-STK D",
};

const char *choice_key_name(int place)
{
    static char one[127 - 33][2];
    if (place > 32 && place < 127) {
        char *s = one[place - 33];
        s[0] = (char)(place >= 'a' && place <= 'z' ? place - 'a' + 'A' : place);
        return s;
    }
    for (int i = 0; i < KEY_NAMES; i++) if (g_key_name[i].place == place) return g_key_name[i].name;
    return NULL;
}

const char *choice_pad_name(int input)
{
    return input > 0 && input < OS_PAD_INPUTS ? g_pad_name[input] : NULL;
}

static int key_named(const char *name)
{
    if (name[0] && !name[1]) return name[0] >= 'A' && name[0] <= 'Z' ? name[0] - 'A' + 'a' : name[0] > 32 ? name[0] : 0;
    for (int i = 0; i < KEY_NAMES; i++) if (!strcmp(g_key_name[i].name, name)) return g_key_name[i].place;
    return 0;
}

static int pad_named(const char *name)
{
    for (int i = 1; i < OS_PAD_INPUTS; i++) if (!strcmp(g_pad_name[i], name)) return i;
    return 0;
}

/* What a race has on the keyboard besides the six: the views (F1 .. F8, C), the mirror and the
   radar (R, M), the pause and the CD player (P, Pause; Space in Rally), back on the road
   (Backspace), the picture and the window (F5, F9 .. F12), and the menus' Enter and Esc. */
int choice_key_reserved(int place)
{
    static const int its[] = { OS_KEY_ESCAPE, OS_KEY_RETURN, OS_KEY_KP_ENTER, OS_KEY_SPACE, OS_KEY_PAUSE, OS_KEY_BACKSPACE, 'c', 'm', 'p', 'r' };
    if (place >= OS_KEY_F1 && place <= OS_KEY_F12) return 1;
    for (size_t i = 0; i < sizeof its / sizeof *its; i++) if (its[i] == place) return 1;
    return 0;
}

int choice_pad_reserved(int input)
{
    return input == OS_PAD_X || input == OS_PAD_Y || input == OS_PAD_START || input == OS_PAD_BACK || input == OS_PAD_GUIDE;
}

void choice_reset(control_choice *c)
{
    memset(c, 0, sizeof *c);
    for (int p = 0; p < OS_PLAYERS; p++)
        for (int i = 0; i < OS_CONTROLS; i++) c->key[p][i] = c->pad[p][i] = CHOICE_ORIGINAL(p, i);
}

int choice_touched(const control_choice *c, int player)
{
    if (c->which[player] != CHOICE_PAD_AUTOMATIC) return 1;
    for (int i = 0; i < OS_CONTROLS; i++)
        if (c->key[player][i] != CHOICE_ORIGINAL(player, i) || c->pad[player][i] != CHOICE_ORIGINAL(player, i)) return 1;
    return 0;
}

static int value_has(int value, int code, choice_has has)
{
    if (value > 0) return value == code ? 2 : 0;
    return has(CHOICE_PLAYER_OF(value), CHOICE_CONTROL_OF(value), code);
}

int choice_set(control_choice *c, int pads, int player, int control, int code, choice_has has)
{
    int (*table)[OS_CONTROLS] = pads ? c->pad : c->key;
    const int old = table[player][control];
    int changed = -1;
    if (value_has(old, code, has) == 2) return -1;            /* it is that one already, in every game */
    for (int p = 0; p < OS_PLAYERS && changed < 0; p++)
        for (int i = 0; i < OS_CONTROLS && changed < 0; i++) {
            if ((p == player && i == control) || (pads && p != player)) continue;
            if (value_has(table[p][i], code, has)) { table[p][i] = old; changed = p * OS_CONTROLS + i; }
        }
    table[player][control] = code;
    return changed;
}

static int same_device(const control_device *a, const control_device *b, int with_serial)
{
    return !strcmp(a->kind, b->kind) && (!with_serial || (a->serial[0] && !strcmp(a->serial, b->serial)));
}

void choice_share(const control_choice *c, const control_device *there, int n, int players,
                  const int had[OS_PLAYERS], int whose[OS_PLAYERS])
{
    int taken[CHOICE_DEVICES] = { 0 };
    if (n > CHOICE_DEVICES) n = CHOICE_DEVICES;
    for (int p = 0; p < OS_PLAYERS; p++) whose[p] = -1;
    /* the given ones first: the very one by its number, else one of the same kind */
    for (int serial = 1; serial >= 0; serial--)
        for (int p = 0; p < players; p++)
            for (int i = 0; i < n && c->which[p] == CHOICE_PAD_GIVEN && whose[p] < 0; i++)
                if (!taken[i] && same_device(&c->device[p], &there[i], serial)) { whose[p] = i; taken[i] = 1; }
    for (int p = 0; p < players; p++)
        if (c->which[p] == CHOICE_PAD_AUTOMATIC && had[p] >= 0 && had[p] < n && !taken[had[p]]) { whose[p] = had[p]; taken[had[p]] = 1; }
    for (int p = 0; p < players; p++)
        for (int i = 0; i < n && c->which[p] == CHOICE_PAD_AUTOMATIC && whose[p] < 0; i++)
            if (!taken[i]) { whose[p] = i; taken[i] = 1; }
}

/* ---- the file: "player1.brake.key=L CTRL", "player2.left.pad=@player2.right" (that control's
   original), "player1.controller=none" or a kind, a number ("-": none) and a name ---- */

static int control_named(const char *word)
{
    for (int i = 0; i < OS_CONTROLS; i++) if (!strcmp(word, g_word[i])) return i;
    return -1;
}

void choice_load(control_choice *c, const char *path)
{
    char line[256];
    choice_reset(c);
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        int player, of, at = 0;
        char word[24], what[8], other[24];
        line[strcspn(line, "\r\n")] = 0;
        if (sscanf(line, "player%d.controller=%n", &player, &at) == 1 && at && player >= 1 && player <= OS_PLAYERS) {
            control_device *d = &c->device[player - 1];
            const char *value = line + at;
            int name = 0;
            if (!strcmp(value, "none")) { c->which[player - 1] = CHOICE_PAD_NONE; continue; }
            if (sscanf(value, "%39s %39s %n", d->kind, d->serial, &name) < 2) continue;
            if (!strcmp(d->serial, "-")) d->serial[0] = 0;
            snprintf(d->name, sizeof d->name, "%s", name ? value + name : "");
            c->which[player - 1] = CHOICE_PAD_GIVEN;
            continue;
        }
        if (sscanf(line, "player%d.%23[a-z_].%7[a-z]=%n", &player, word, what, &at) != 3 || !at || player < 1 || player > OS_PLAYERS) continue;
        const int control = control_named(word), pads = !strcmp(what, "pad");
        const char *value = line + at;
        int code;
        if (control < 0 || (!pads && strcmp(what, "key"))) continue;
        if (sscanf(value, "@player%d.%23[a-z_]", &of, other) == 2)
            code = of >= 1 && of <= OS_PLAYERS && control_named(other) >= 0 ? CHOICE_ORIGINAL(of - 1, control_named(other)) : 0;
        else {
            code = pads ? pad_named(value) : key_named(value);
            if (code && (pads ? choice_pad_reserved(code) : choice_key_reserved(code))) code = 0;
        }
        if (!code) { fprintf(stderr, "%s: not understood: %s\n", path, line); continue; }
        (pads ? c->pad : c->key)[player - 1][control] = code;
    }
    fclose(f);
}

int choice_save(const control_choice *c, const char *path)
{
    char temporary[1100];
    int touched = 0;
    for (int p = 0; p < OS_PLAYERS; p++) touched |= choice_touched(c, p);
    if (!touched) {                                          /* nothing chosen: no file, as before there was a page */
        FILE *f = fopen(path, "r");
        if (!f) return 1;
        fclose(f);
        return remove(path) == 0;
    }
    snprintf(temporary, sizeof temporary, "%s.tmp", path);
    FILE *f = fopen(temporary, "w");
    if (!f) return 0;
    for (int p = 0; p < OS_PLAYERS; p++) {
        for (int pads = 0; pads < 2; pads++)
            for (int i = 0; i < OS_CONTROLS; i++) {
                const int v = (pads ? c->pad : c->key)[p][i];
                if (v == CHOICE_ORIGINAL(p, i)) continue;
                fprintf(f, "player%d.%s.%s=", p + 1, g_word[i], pads ? "pad" : "key");
                if (v < 0) fprintf(f, "@player%d.%s\n", CHOICE_PLAYER_OF(v) + 1, g_word[CHOICE_CONTROL_OF(v)]);
                else fprintf(f, "%s\n", pads ? choice_pad_name(v) : choice_key_name(v));
            }
        if (c->which[p] == CHOICE_PAD_NONE) fprintf(f, "player%d.controller=none\n", p + 1);
        if (c->which[p] == CHOICE_PAD_GIVEN)
            fprintf(f, "player%d.controller=%s %s %s\n", p + 1, c->device[p].kind, c->device[p].serial[0] ? c->device[p].serial : "-", c->device[p].name);
    }
    const int bad = fflush(f) != 0;
    return fclose(f) == 0 && !bad && rename(temporary, path) == 0;
}
