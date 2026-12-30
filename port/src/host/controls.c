/*
 * controls.c - the six controls of a race, from the keys and the game controllers of whichever
 * host (host/input.h): the rules, with nothing of a window system in them.
 *
 * KEYS: the game's own CONFIG\CONTROLS.CFG (0x1b2f4 reads it: six records of
 * 0x1c bytes, then 0x28 joystick-calibration records, then ten ints -- the
 * joystick's port numbers).  A record, seven ints:
 *     +0x00  1 = in use
 *     +0x04  1 = a joystick AXIS (else a button)
 *     +0x08  kind: 1 key, 0 joystick (as it reads), 2 joystick used as a switch
 *     +0x0c  port slot          +0x10  axis number
 *     +0x14  the side that counts: +1 or -1 (a control fires only when the
 *            word's sign is this -- how one axis serves two controls)
 *     +0x18  the key's keyboard scan code / the button's bit
 * The file as shipped: Up, Down, Left, Right, Alt, Ctrl.  The scan codes are
 * the PC keyboard's, where the arrows and the number pad's 8 / 2 / 4 / 6 are
 * the same four codes and so are the two Ctrls and the two Alts: both of each
 * pair work here.
 *
 * GAME CONTROLLER: Rally imports both calibrated DOS bindings when present.
 * The host layout for keyboard-only profiles is: left stick = the steering axis,
 * triggers = accelerate / brake axes, with the game's own treatment of an
 * axis (0x24e1c..): scaled to +-0x3ff, nothing under 0x66.  Buttons A / B and
 * the d-pad are switches, as keys are.  The first controller is the first
 * player's, the next one the second's; the first works the menus.
 *
 * What was chosen on the launcher's CONTROLS page (host/control_choice.h) comes over all that,
 * control by control, once a game is begun; the launcher itself always has the first controller.
 */
#include <stdio.h>
#include <string.h>
#include "common/series/control_sampler.h"
#include "engine/keys.h"
#include "host/control_choice.h"
#include "host/controls.h"
#include "host/host.h"
#include "host/input.h"
#include "host/port.h"
#include "host/settings.h"
#include "engine/state.h"

static void pad_find(void);

/* one player's keys and controller, control by control (accelerate, brake, left, right, gear up,
   gear down) */
typedef struct {
    int key[6][2];                         /* each control's key by its place, and its twin (the other Ctrl, the number pad) */
    int pad[6][2];                         /* a button, and one side of an axis (OS_PAD_); 0: none */
} controls_bindings;

static controls_bindings g_bind[OS_PLAYERS];
static int g_pad[OS_PLAYERS];              /* each one's controller, 0: none */
static int g_players = 1;                  /* how many are read: each has the next controller */
static int g_ready, g_menu = 1;
static rally_control_file g_rally_bindings;
static int g_rally_custom[2], g_rally_menu_held, g_rally_menu_bindings, g_rally_menu_active;
static int g_rally_have_bank;
static int g_menu_device;                  /* SETUP.CFG +0x98: the menus of Rally and Screamer 2 look at the first player's controls */
static int g_rally_steer[2];               /* each player's steering sensitivity where one was chosen: tenths (settings.h, rally_steering) */
static int32_t g_rally_file_steer[2][2];   /* and what the file has for it, left and right */
static int g_stick_was[2];                 /* the stick as menu arrows: -1 / 0 / +1, across and up-down */
static control_choice g_choice;            /* the launcher's CONTROLS page, as its file has it */
static int g_chosen[OS_PLAYERS];           /* that page has something for this player */
static int g_pads_chosen;                  /* ... and says for one of them which controller he has */
static int g_pads_given;                   /* they have been given out as it says (pads_given) */
static int g_capture, g_captured;          /* the page waits for an input: controls_capture */
static int g_capture_pad[CHOICE_DEVICES];
static signed char g_capture_was[CHOICE_DEVICES][OS_AXES];
static int g_start_key = OS_KEY_RETURN, g_back_key = OS_KEY_ESCAPE;   /* START and BACK (controls_start_back) */

/* a DOS configuration with a joystick in it: that file says which player has which */
static int pads_by_dos(void)
{
    return g_rally_custom[0] || g_rally_custom[1];
}

/* PC keyboard scan code -> the key's place, with the twin of the keys the PC cannot tell apart */
static void scan_places(int scan, int out[2])
{
    static const short row[0x59] = {
        [0x01] = OS_KEY_ESCAPE, [0x02] = '1', '2', '3', '4',
        '5', '6', '7', '8', '9', '0',
        '-', '=', OS_KEY_BACKSPACE, OS_KEY_TAB,
        [0x10] = 'q', 'w', 'e', 'r', 't', 'y',
        'u', 'i', 'o', 'p', '[',
        ']', OS_KEY_RETURN, OS_KEY_LCTRL,
        [0x1e] = 'a', 's', 'd', 'f', 'g', 'h',
        'j', 'k', 'l', ';', '\'',
        '`', OS_KEY_LSHIFT, '\\',
        [0x2c] = 'z', 'x', 'c', 'v', 'b', 'n',
        'm', ',', '.', '/', OS_KEY_RSHIFT,
        OS_KEY_KP_MULTIPLY, OS_KEY_LALT, OS_KEY_SPACE, OS_KEY_CAPSLOCK,
        [0x3b] = OS_KEY_F1, OS_KEY_F2, OS_KEY_F3, OS_KEY_F4, OS_KEY_F5,
        OS_KEY_F6, OS_KEY_F7, OS_KEY_F8, OS_KEY_F9, OS_KEY_F10,
        [0x47] = OS_KEY_HOME, OS_KEY_UP, OS_KEY_PAGEUP, OS_KEY_KP_MINUS,
        OS_KEY_LEFT, OS_KEY_KP_5, OS_KEY_RIGHT, OS_KEY_KP_PLUS, OS_KEY_END,
        OS_KEY_DOWN, OS_KEY_PAGEDOWN, OS_KEY_INSERT, OS_KEY_DELETE,
        [0x57] = OS_KEY_F11, OS_KEY_F12,
    };
    static const struct { int scan; int twin; } twins[] = {
        { 0x1d, OS_KEY_RCTRL }, { 0x38, OS_KEY_RALT }, { 0x1c, OS_KEY_KP_ENTER },
        { 0x47, OS_KEY_KP_7 }, { 0x48, OS_KEY_KP_8 }, { 0x49, OS_KEY_KP_9 },
        { 0x4b, OS_KEY_KP_4 }, { 0x4d, OS_KEY_KP_6 }, { 0x4f, OS_KEY_KP_1 },
        { 0x50, OS_KEY_KP_2 }, { 0x51, OS_KEY_KP_3 }, { 0x52, OS_KEY_KP_0 },
        { 0x53, OS_KEY_KP_PERIOD },
    };
    out[0] = (scan > 0 && scan < 0x59) ? row[scan] : OS_KEY_NONE;
    out[1] = OS_KEY_NONE;
    for (unsigned i = 0; i < sizeof twins / sizeof twins[0]; i++)
        if (twins[i].scan == scan) out[1] = twins[i].twin;
}

/* the controller's layout, the port's own: control by control, a button and an axis' side */
static const int g_pad_layout[6][2] = {
    { OS_PAD_A, OS_PAD_RT }, { OS_PAD_B, OS_PAD_LT }, { OS_PAD_LEFT, OS_PAD_LS_LEFT }, { OS_PAD_RIGHT, OS_PAD_LS_RIGHT },
    { OS_PAD_RB, OS_PAD_NONE }, { OS_PAD_LB, OS_PAD_NONE },
};

/* the inputs that are one side of an axis: from OS_PAD_LT on */
static const struct { int axis, side; } g_pad_side[OS_PAD_INPUTS] = {
    [OS_PAD_LT] = { OS_AXIS_LT, 1 }, [OS_PAD_RT] = { OS_AXIS_RT, 1 },
    [OS_PAD_LS_LEFT] = { OS_AXIS_LX, -1 }, [OS_PAD_LS_RIGHT] = { OS_AXIS_LX, 1 },
    [OS_PAD_LS_UP] = { OS_AXIS_LY, -1 }, [OS_PAD_LS_DOWN] = { OS_AXIS_LY, 1 },
    [OS_PAD_RS_LEFT] = { OS_AXIS_RX, -1 }, [OS_PAD_RS_RIGHT] = { OS_AXIS_RX, 1 },
    [OS_PAD_RS_UP] = { OS_AXIS_RY, -1 }, [OS_PAD_RS_DOWN] = { OS_AXIS_RY, 1 },
};
static int pad_on_axis(int input) { return input >= OS_PAD_LT && input < OS_PAD_INPUTS; }

/* DEFCTRL.CFG's keys, for when there is no file: Screamer's one bank, the two of the others */
static const int g_scan_screamer[6] = { 0x48, 0x50, 0x4b, 0x4d, 0x38, 0x1d };
static const int g_scan_rally[2][6] = {
    {0x48, 0x50, 0x4b, 0x4d, 0x36, 0x1d},
    {0x11, 0x2d, 0x1e, 0x20, 0x03, 0x02}
};

/* the keys a game has by itself: its file's `have` banks of records, the older key_ lines of the
   port's settings over the first player's */
static void original_keys(int game, int rec[2][6][7], int have, const char *const key[6], int out[2][6][2])
{
    const int rally = game == OS_GAME_RALLY;
    memset(out, 0, 2 * sizeof *out);
    for (int i = 0; i < 6; i++) {
        int *first = out[0][i];
        if (!rally) scan_places(g_scan_screamer[i], first);
        if (rally) {
            for (int player = 0; player < 2; player++) {
                const int *binding = rec[player][i];
                int scan = g_scan_rally[player][i];
                if (have) scan = binding[0] == 1 && binding[2] != 0 && binding[2] != 2 ? binding[6] : 0;
                scan_places(scan, out[player][i]);
            }
        }
        if (game == OS_GAME_SCREAMER2) scan_places(g_scan_rally[1][i], out[1][i]);
        /* a record that is a key, in use, counting on its positive side */
        for (int player = 0; !rally && player < have; player++)
            if (rec[player][i][0] == 1 && rec[player][i][2] == 1 && rec[player][i][5] == 1) {
                int k[2];
                scan_places(rec[player][i][6], k);
                if (k[0] != OS_KEY_NONE) memcpy(out[player][i], k, sizeof k);
            }
        if (key && key[i] && key[i][0]) {
            const int k = host_key_named(key[i]);
            if (k != OS_KEY_NONE) { first[0] = k; first[1] = OS_KEY_NONE; }
            else fprintf(stderr, "openscreamer.cfg: no key is called \"%s\"\n", key[i]);
        }
    }
}

/* Rally's STARTL 0x29c24 reads two consecutive six-record keyboard/joystick banks; Screamer 2's
   file has the same two, Screamer's one. */
static int read_banks(int game, FILE *f, int rec[2][6][7])
{
    int have = (int)fread(rec, sizeof rec[0], game == OS_GAME_SCREAMER ? 1 : 2, f);
    return game == OS_GAME_RALLY && have < 2 ? 0 : have;
}

int controls_original_key(int game, int player, int control, int place[2])
{
    int rec[2][6][7], have = 0;
    char word[6][40];
    const char *key[6];
    int all[2][6][2];
    FILE *f = os_game_config_open(game, "CONTROLS.CFG");
    if (!f) f = os_game_config_open(game, "DEFCTRL.CFG");
    if (f) { have = read_banks(game, f, rec); fclose(f); }
    cfg_key_names(game, word);
    for (int k = 0; k < 6; k++) key[k] = word[k];
    original_keys(game, rec, have, key, all);
    for (int k = 0; k < 2; k++) place[k] = all[player][control][k] < OS_KEY_HOST ? all[player][control][k] : OS_KEY_OTHER;
    return place[0] != OS_KEY_NONE;
}

/* The CONTROLS page's choices over the game's own.  A player with a DOS joystick in Rally's file
   keeps that until something is chosen for him; then the file's joystick is out, and a control
   it had is the original's key again. */
static void choice_apply(void)
{
    const int rally = os_game() == OS_GAME_RALLY, were_chosen = g_pads_chosen;
    char path[1100];
    snprintf(path, sizeof path, "%s/launcher.controls", os_home_dir());
    choice_load(&g_choice, path);
    if (os_both_games() && !getenv("OS_GAME_CHOSEN")) choice_reset(&g_choice);      /* (the launcher's own pages) */
    g_pads_chosen = 0;
    int own[2][6][2];
    for (int p = 0; p < 2; p++) for (int i = 0; i < 6; i++) memcpy(own[p][i], g_bind[p].key[i], sizeof own[p][i]);
    for (int p = 0; p < 2; p++) {
        g_chosen[p] = choice_touched(&g_choice, p);
        g_pads_chosen |= g_choice.which[p] != CHOICE_PAD_AUTOMATIC;
        for (int i = 0; i < 6 && rally && g_chosen[p] && g_rally_custom[p]; i++) {
            rally_binding *b = &g_rally_bindings.bank[p][i];
            if (b->enabled != 1 || (b->kind != 0 && b->kind != 2)) continue;
            *b = (rally_binding){ .enabled = 1, .kind = 1, .polarity = 1, .value = g_scan_rally[p][i] };
            scan_places(b->value, own[p][i]);
        }
        if (g_chosen[p]) g_rally_custom[p] = 0;
        /* (Screamer has one player, who may have changed places with the second of the other two) */
        if (os_game() == OS_GAME_SCREAMER && p == 1) for (int i = 0; i < 6; i++) scan_places(g_scan_rally[1][i], own[1][i]);
    }
    for (int p = 0; p < 2; p++)
        for (int i = 0; i < 6 && g_chosen[p] && !(p == 1 && os_game() == OS_GAME_SCREAMER); i++) {
            const int k = g_choice.key[p][i], b = g_choice.pad[p][i];
            int *to = g_bind[p].key[i];
            if (k < 0) memcpy(to, own[CHOICE_PLAYER_OF(k)][CHOICE_CONTROL_OF(k)], 2 * sizeof *to);
            else { to[0] = k; to[1] = OS_KEY_NONE; }
            if (b < 0) memcpy(g_bind[p].pad[i], g_pad_layout[CHOICE_CONTROL_OF(b)], sizeof g_pad_layout[0]);
            else { g_bind[p].pad[i][0] = pad_on_axis(b) ? OS_PAD_NONE : b; g_bind[p].pad[i][1] = pad_on_axis(b) ? b : OS_PAD_NONE; }
        }
    g_pads_given = 0;
    if (were_chosen && !g_pads_chosen)                       /* in the order they were connected again */
        for (int p = 0; p < OS_PLAYERS; p++) if (g_pad[p]) { host_pad_close(g_pad[p]); g_pad[p] = 0; }
}

void controls_init(const char *const key[6])
{
    const int rally = os_game() == OS_GAME_RALLY;
    int rec[2][6][7];
    int have = 0;
    int keys[2][6][2];
    FILE *f = os_config_open("CONTROLS.CFG");
    if (!f) f = os_config_open("DEFCTRL.CFG");
    g_rally_have_bank = g_rally_menu_active = g_rally_menu_held = g_rally_menu_bindings = 0;
    memset(g_rally_custom, 0, sizeof g_rally_custom);
    g_players = 1;
    memset(g_bind, 0, sizeof g_bind);
    for (int p = 0; p < OS_PLAYERS; p++) memcpy(g_bind[p].pad, g_pad_layout, sizeof g_pad_layout);
    if (f) {
        have = read_banks(os_game(), f, rec);
        if (rally && have) {
            memcpy(g_rally_bindings.bank, rec, sizeof rec);
            g_rally_have_bank = 1;
            if (fread(g_rally_bindings.calibration, sizeof g_rally_bindings.calibration, 1, f) &&
                fread(g_rally_bindings.port, sizeof g_rally_bindings.port, 1, f)) {
                for (int player = 0; player < 2; ++player)
                    for (int i = 0; i < 6; ++i) {
                        const rally_binding *b = &g_rally_bindings.bank[player][i];
                        if (b->enabled == 1 && (b->kind == 0 || b->kind == 2))
                            g_rally_custom[player] = 1;
                    }
            }
        }
        fclose(f);
    }
    for (int p = 0; p < 2; p++) {
        g_rally_steer[p] = rally ? rally_steering(p) : 0;
        for (int i = 0; i < 2; i++) g_rally_file_steer[p][i] = g_rally_bindings.bank[p][2 + i].value;
    }
    original_keys(os_game(), rec, have, key, keys);
    for (int p = 0; p < 2; p++) memcpy(g_bind[p].key, keys[p], sizeof keys[p]);
    choice_apply();
    if (rally || os_game() == OS_GAME_SCREAMER2) {
        /* 0x2a374 reads 160 bytes. The menu dispatcher tests +0x98 (Screamer 2: 0x11f298, tested at 0x38953).
         * Standalone installs made from the CD can omit the setup output. */
        int32_t enabled = 1;
        FILE *setup = os_config_open("SETUP.CFG");
        if (setup) {
            if (fseek(setup, 0x98, SEEK_SET) || fread(&enabled, sizeof enabled, 1, setup) != 1)
                enabled = 1;
            fclose(setup);
        }
        g_menu_device = enabled != 0;
    }
    if (pads_by_dos() || g_pads_chosen) pad_find();
    g_ready = 1;
}

const char *controls_key_name(int i)
{
    return host_key_name(g_bind[0].key[i][0]);
}

/* the player who has this controller, or -1 */
static int pad_player(int pad)
{
    for (int p = 0; p < OS_PLAYERS; p++) if (g_pad[p] && g_pad[p] == pad) return p;
    return -1;
}

static int pads_wanted(void)
{
    return pads_by_dos() ? 2 : g_players;
}

int controls_devices(control_device *d)
{
    int pad[CHOICE_DEVICES];
    const int n = host_pads(pad);
    for (int i = 0; i < n; i++) host_pad_is(pad[i], &d[i]);
    return n;
}

/* The controllers as the CONTROLS page gives them.  Asked at every look for events while one is
   missing: only what has come or gone since is worth the work. */
static void pads_given(void)
{
    static int seen = -1, wanted;
    static control_choice of;
    control_device d[CHOICE_DEVICES];
    int pad[CHOICE_DEVICES], had[OS_PLAYERS], whose[OS_PLAYERS], now[OS_PLAYERS];
    const int n = host_pads(pad);
    if (g_pads_given && seen == n && wanted == pads_wanted() && !memcmp(&of, &g_choice, sizeof of)) return;
    g_pads_given = 1; seen = n; wanted = pads_wanted(); of = g_choice;
    for (int i = 0; i < n; i++) host_pad_is(pad[i], &d[i]);
    for (int p = 0; p < OS_PLAYERS; p++) {
        had[p] = -1;
        for (int i = 0; i < n; i++) if (pad_player(pad[i]) == p) had[p] = i;
    }
    choice_share(&g_choice, d, n, wanted, had, whose);
    for (int p = 0; p < OS_PLAYERS; p++) now[p] = whose[p] >= 0 && host_pad_open(pad[whose[p]]) ? pad[whose[p]] : 0;
    for (int p = 0; p < OS_PLAYERS; p++) { if (g_pad[p]) host_pad_close(g_pad[p]); g_pad[p] = now[p]; }
}

static void pad_find(void)
{
    if (g_pads_chosen) { pads_given(); return; }
    int pad[CHOICE_DEVICES];
    const int n = host_pads(pad);
    for (int p = 0; p < pads_wanted(); p++)
        for (int i = 0; !g_pad[p] && i < n; i++)
            if (pad_player(pad[i]) < 0 && host_pad_open(pad[i])) g_pad[p] = pad[i];
}

void controls_pads_look(void)
{
    if (!g_pad[0]) pad_find();
}

void controls_pad_added(int pad)
{
    if (g_pads_chosen) { g_pads_given = 0; pad_find(); return; }
    for (int p = 0; p < pads_wanted(); p++)
        if (!g_pad[p] && pad_player(pad) < 0 && host_pad_open(pad)) g_pad[p] = pad;
}

void controls_pad_removed(int pad)
{
    int p = pad_player(pad);
    if (p < 0) return;
    host_pad_close(pad);
    if (g_pads_chosen) { g_pad[p] = 0; g_pads_given = 0; pad_find(); return; }
    for (; p < OS_PLAYERS - 1; p++) g_pad[p] = g_pad[p + 1];      /* (the next players' move up) */
    g_pad[OS_PLAYERS - 1] = 0;
}

/* a player above the first is there from the first time it is read */
static void player_joins(int player)
{
    if (player < g_players) return;
    g_players = player + 1;
    pad_find();
}

void controls_menu_mode(int on) { g_menu = on; }
void controls_start_back(int start, int back) { g_start_key = start; g_back_key = back; }

static int pad_button(int player, int control)
{
    const int b = g_bind[player].pad[control][0];
    return b != OS_PAD_NONE && host_pad_button(g_pad[player], b);
}

/* how far a control's axis is over to its side: 0 .. 32768 */
static int pad_side(int player, int control)
{
    const int in = g_bind[player].pad[control][1];
    if (in == OS_PAD_NONE) return 0;
    const int v = host_pad_axis(g_pad[player], g_pad_side[in].axis) * g_pad_side[in].side;
    return v > 0 ? v : 0;
}

int controls_pad(int player, int sw[6])
{
    /* OS_PADTEST6="n:bits,n:bits...": a controller that is not there -- from its n-th asking on,
       the six controls held as the bits say (1 accelerate, 2 brake, 4 left, 8 right, 16 gear up,
       32 gear down) */
    if (player == 0 && getenv("OS_PADTEST6")) {
        static int asked;
        int bits = 0, n, b;
        asked++;
        for (const char *p = getenv("OS_PADTEST6"); p && sscanf(p, "%d:%d", &n, &b) == 2; p = strchr(p, ','), p = p ? p + 1 : NULL)
            if (asked >= n) bits = b;
        for (int k = 0; k < 6; k++) sw[k] = (bits >> k) & 1;
        return 1;
    }
    player_joins(player);
    if (!g_pad[player]) pad_find();
    if (!g_pad[player]) return 0;
    host_pads_update();
    for (int k = 0; k < 6; k++)
        sw[k] = pad_button(player, k) | (k == 2 || k == 3 ? pad_side(player, k) > 16000 : player_axis(pad_side(player, k)) > 0x1ff);
    return 1;
}

/* a player's game controller's two motors, 0..1 each (the heavy one, the light one); called every picture */
void controls_rumble(int player, float low, float high)
{
    const int l = low <= 0.0f ? 0 : low >= 1.0f ? 65535 : (int)(low * 65535.0f);
    const int h = high <= 0.0f ? 0 : high >= 1.0f ? 65535 : (int)(high * 65535.0f);
    host_pad_rumble(g_pad[player], l & ~0x7ff, h & ~0x7ff);          /* (32 steps: no need to tell it of less) */
}

static int key_down(const int key[2])
{
    return (key[0] != OS_KEY_NONE && host_key_held(key[0])) || (key[1] != OS_KEY_NONE && host_key_held(key[1]));
}

/* DOSBox-X's untimed gameport counts 0..128 reads. The original timer
 * consumes two reads after OUT before starting its counter (0x40091). */
static int rally_pad_ticks(int port, int axis, int *ticks)
{
    if (!g_pad[0] || port != 0x201) return 0;
    const int second = axis >= 2 && g_pad[1];
    static const int axes[] = {OS_AXIS_LX, OS_AXIS_LY, OS_AXIS_RX, OS_AXIS_RY};
    int value = host_pad_axis(g_pad[second], axes[second ? axis-2 : axis]);
    int count = (value + 32768) / 512;
    *ticks = count > 2 ? count-2 : 0;
    return 1;
}

static int rally_pad_buttons(int port)
{
    if (!g_pad[0] || port != 0x201) return 0;
    const int second = g_pad[1] ? g_pad[1] : g_pad[0];
    return host_pad_button(g_pad[0], OS_PAD_A)
        | (host_pad_button(g_pad[0], OS_PAD_B) << 1)
        | (host_pad_button(second, g_pad[1] ? OS_PAD_A : OS_PAD_X) << 2)
        | (host_pad_button(second, g_pad[1] ? OS_PAD_B : OS_PAD_Y) << 3);
}

int controls_rally_steering(int player)
{
    return (unsigned)player < 2 ? g_rally_steer[player] : 0;
}

/* SETUP writes the sensitivity into the records of both sides (ST.EXE 0x150e2), where the game finds it
   for an axis (0x29414) and for its menus' threshold (0x302e0) */
static void rally_steer_records(int player)
{
    for (int i = 0; i < 2; i++) {
        rally_binding *b = &g_rally_bindings.bank[player][2 + i];
        if (b->enabled == 1 && b->axis_binding == 1 && b->kind == 0)
            b->value = g_rally_steer[player] ? g_rally_steer[player] : g_rally_file_steer[player][i];
    }
}

static float rally_pedal(int word, int polarity)
{
    if ((word < 0 ? -1 : 1) != polarity) return 0;
    return fminf(1, fabsf((float)word) / 1023.f);
}

static void rally_custom_input(int player, player_input *me, controls_state *out)
{
    static const rally_gameport device = {rally_pad_ticks, rally_pad_buttons};
    const rally_binding *bank = g_rally_bindings.bank[player];
    int32_t *words = me->words;
    int pressed[6];
    for (int i = 0; i < 6; ++i) pressed[i] = key_down(g_bind[player].key[i]);
    rally_steer_records(player);
    rally_sample_bank(&g_rally_bindings, player, pressed, &device, words);
    int kind = bank[2].kind;
    float combined = fmaxf(-1, fminf(1, ((double)(kind == 1 ? words[3] : 0) - words[2])/1024.));
    *out = (controls_state){
        .throttle = rally_pedal(words[0], bank[0].polarity),
        .brake = rally_pedal(words[1], bank[1].polarity),
        .brake_analog = bank[1].kind == 0, .steer_analog = kind == 0,
        .steer = kind == 0 ? combined : -combined,
        .steer_switches = {words[2] != 0, words[3] != 0},
    };
    player_gears(me, rally_pedal(words[4], bank[4].polarity) != 0, rally_pedal(words[5], bank[5].polarity) != 0, out);
}

/* STARTL keeps the command held (0x134378) from page to page: a key still down when a page
   comes counted on the page it was pressed on.  -1: what is held is seen at the first look.
   2: a race's result page -- the race left the value at the ENTER that began it. */
void controls_rally_menu_bindings(int on)
{
    g_rally_menu_active = on;
    g_rally_menu_bindings = on && g_rally_custom[0];
    g_rally_menu_held = on == 2 ? 16 : -1;
}

static const struct { unsigned mask; int key; } g_rally_commands[] = {
    {32, OS_KEY_ESCAPE}, {16, OS_KEY_RETURN}, {2, OS_KEY_DOWN}, {1, OS_KEY_UP},
    {4, OS_KEY_LEFT}, {8, OS_KEY_RIGHT}, {64, OS_KEY_BACKSPACE}
};
#define RALLY_COMMANDS (sizeof g_rally_commands / sizeof *g_rally_commands)

/* The arrows a result page has used (rally_consume_arrow), and when: what was
   in the event queue already had set its byte before the page cleared it. */
static unsigned g_rally_consumed;
static unsigned g_rally_consumed_at;

static unsigned rally_command(int key)
{
    for (unsigned i = 0; i < RALLY_COMMANDS; ++i)
        if (g_rally_commands[i].key == key) return g_rally_commands[i].mask;
    return key == OS_KEY_KP_ENTER ? 16 : 0;
}

void controls_rally_consume(int key)
{
    rally_consume_arrow(rally_command(key), &g_rally_consumed);
    g_rally_consumed_at = host_event_time();
}

void controls_key_made(int key, unsigned at)
{
    if ((int32_t)(at - (g_rally_consumed_at + 1)) >= 0) g_rally_consumed &= ~rally_command(key);
}

int controls_rally_menu_key(player_input *me, int event, int allow_accelerator)
{
    if (!g_rally_menu_active || event == OS_KEY_F10 || event == OS_KEY_F11) return event;
    controls_state sampled;
    const rally_binding *bank = g_rally_have_bank && g_menu_device ? g_rally_bindings.bank[0] : NULL;
    if (bank) rally_custom_input(0, me, &sampled);
    unsigned keys = rally_command(event);
    for (unsigned i = 0; i < RALLY_COMMANDS; ++i)
        if (host_key_held(g_rally_commands[i].key)) keys |= g_rally_commands[i].mask;
    if (host_key_held(OS_KEY_KP_ENTER)) keys |= 16;
    keys = rally_live_keys(keys, &g_rally_consumed);
    if (rally_command(event) & g_rally_consumed) event = 0;
    if (g_rally_menu_held < 0)
        rally_navigation_mask(bank, me->words, keys & ~rally_command(event), allow_accelerator, &g_rally_menu_held);
    int mask = rally_navigation_mask(bank, me->words, keys,
                                     allow_accelerator, &g_rally_menu_held);
    for (unsigned i = 0; i < RALLY_COMMANDS; ++i)
        if (mask == (int)g_rally_commands[i].mask) return g_rally_commands[i].key;
    return keys || g_rally_menu_held ? 0 : event;
}

static int key_free(int key)
{
    for (int p = 0; p < g_players; p++)
        for (int i = 0; i < 6; i++)
            if (g_bind[p].key[i][0] == key) return 0;
    return 1;
}

/* what a player holds now: the keys, and the controller with them */
static void sample(int player, player_sample *now)
{
    const controls_bindings *b = &g_bind[player];
    int *sw = now->held;
    *now = (player_sample){ 0 };
    for (int i = 0; i < 6; i++) sw[i] = key_down(b->key[i]);
    /* A and Z as well, when they are nobody's: Alt is a poor gear lever under a window manager */
    if (player == 0 && os_game() != OS_GAME_RALLY) {
        if (host_key_held('a') && key_free('a')) sw[4] = 1;
        if (host_key_held('z') && key_free('z')) sw[5] = 1;
    }
    if (g_pad[player] && (player == 0 || !pads_by_dos() || g_chosen[player])) {
        for (int i = 0; i < 6; i++) sw[i] |= pad_button(player, i);
        for (int i = 4; i < 6; i++) sw[i] |= player_axis(pad_side(player, i)) > 0x1ff;     /* (a gear on a trigger) */
        now->stick = player_axis(pad_side(player, 3)) - player_axis(pad_side(player, 2));
        now->gas   = player_axis(pad_side(player, 0));
        now->stop  = player_axis(pad_side(player, 1));
    }
    /* OS_PADTEST="stick,right trigger,left trigger" (raw, +-32767):
       a controller that is not there, held so -- I have no hands to hold one */
    if (player == 0 && getenv("OS_PADTEST")) {
        int v[3] = { 0, 0, 0 };
        sscanf(getenv("OS_PADTEST"), "%d,%d,%d", &v[0], &v[1], &v[2]);
        now->stick = player_axis(v[0]); now->gas = player_axis(v[1]); now->stop = player_axis(v[2]);
    }
    /* Rally's sensitivity, as 0x29414 has it; over the whole lock counts as the lock (0x17fe0) */
    if (player < 2 && g_rally_steer[player]) {
        const int v = now->stick * g_rally_steer[player] / 10;
        now->stick = v > 0x400 ? 0x400 : v < -0x400 ? -0x400 : v;
    }
}

void controls_held(int player, int sw[6])
{
    player_sample now;
    int pad[6];
    if (!g_ready) controls_init(NULL);
    player_joins(player);
    sample(player, &now);
    for (int k = 0; k < 6; k++) sw[k] = now.held[k];
    if (controls_pad(player, pad)) for (int k = 0; k < 6; k++) sw[k] |= pad[k];
}

int controls_menu_accelerate(void)
{
    if (!g_ready) controls_init(NULL);
    return g_menu_device && key_down(g_bind[0].key[0]);
}

void controls_players(int n)
{
    if (!g_ready) controls_init(NULL);
    const int was = g_players;
    g_players = n < 1 ? 1 : n > OS_PLAYERS ? OS_PLAYERS : n;
    if (g_players > was) pad_find();
}

void controls_read(int player, player_input *me, controls_state *out)
{
    if (!g_ready) controls_init(NULL);
    player_joins(player);
    if (player < 2 && g_rally_custom[player]) {
        rally_custom_input(player, me, out);
        me->sampled_kind_plus_one = g_rally_bindings.bank[player][2].kind + 1;
        return;
    }
    player_sample now;
    sample(player, &now);
    player_step(me, &now, out);
}

/* the key a controller button is, here (0: none) */
static int button_key(int button)
{
    if (!g_menu && !g_pad[1] && (g_rally_custom[0] || g_rally_custom[1]) &&
        (button == OS_PAD_X || button == OS_PAD_Y)) {
        const int bit = button == OS_PAD_X ? 4 : 8;
        for (int p = 0; p < 2; ++p)
            for (int i = 0; i < 6; ++i) {
                const rally_binding *b = &g_rally_bindings.bank[p][i];
                if (b->enabled == 1 && (b->kind == 0 || b->kind == 2) && b->axis_binding != 1 &&
                    (unsigned)b->slot < 10 && g_rally_bindings.port[b->slot] == 0x201 && (b->value & bit)) return 0;
            }
    }
    if (g_menu && g_rally_menu_bindings && button != OS_PAD_START &&
        button != OS_PAD_BACK) return 0;
    switch (button) {
    case OS_PAD_START: return g_start_key;
    case OS_PAD_BACK:  return g_back_key;
    case OS_PAD_Y:     return g_menu ? 0 : g_players > 1 ? OS_KEY_VIEW_1 : 'c';
    case OS_PAD_X:     return g_menu ? 0 : 'm';
    default: break;
    }
    if (!g_menu) return 0;
    switch (button) {
    case OS_PAD_A:     return OS_KEY_RETURN;
    case OS_PAD_B:     return OS_KEY_ESCAPE;
    case OS_PAD_UP:    return OS_KEY_UP;
    case OS_PAD_DOWN:  return OS_KEY_DOWN;
    case OS_PAD_LEFT:  return OS_KEY_LEFT;
    case OS_PAD_RIGHT: return OS_KEY_RIGHT;
    default: return 0;
    }
}

/* ---- the CONTROLS page waits for an input: any controller's ---- */

void controls_capture(int on)
{
    if (on == g_capture) return;
    int pad[CHOICE_DEVICES];
    const int n = on ? host_pads(pad) : 0;
    g_capture = on; g_captured = 0;
    for (int i = 0; i < CHOICE_DEVICES; i++) {
        if (g_capture_pad[i]) host_pad_close(g_capture_pad[i]);
        g_capture_pad[i] = i < n && host_pad_open(pad[i]) ? pad[i] : 0;
        /* (what is held over already is not an answer until it has been let go) */
        for (int a = 0; g_capture_pad[i] && a < OS_AXES; a++) {
            const int v = host_pad_axis(g_capture_pad[i], a);
            g_capture_was[i][a] = v > 16000 ? 1 : v < -16000 ? -1 : 0;
        }
    }
}

int controls_captured(void)
{
    const int input = g_captured;
    g_captured = 0;
    return input;
}

static void capture_axis(int pad, int axis, int v)
{
    const int now = v > 16000 ? 1 : v < -16000 ? -1 : v > 8000 || v < -8000 ? 2 : 0;
    int i = 0;
    while (i < CHOICE_DEVICES && g_capture_pad[i] != pad) i++;
    if (i == CHOICE_DEVICES || now == 2) return;
    /* (the menus' arrows start again from where the stick is left) */
    if (pad_player(pad) == 0 && axis <= OS_AXIS_LY) g_stick_was[axis] = now;
    if (now == g_capture_was[i][axis]) return;
    g_capture_was[i][axis] = (signed char)now;
    for (int in = OS_PAD_LT; now && in < OS_PAD_INPUTS && !g_captured; in++)
        if (g_pad_side[in].axis == axis && g_pad_side[in].side == now) g_captured = in;
}

int controls_original_pad(int control, int input)
{
    const int *own = g_pad_layout[control];
    return own[pad_on_axis(input) || !input] != input ? 0 : own[0] && own[1] ? 1 : 2;
}

void controls_key_label(int place, char label[8])
{
    const char *name = choice_key_name(place);
    snprintf(label, 8, "%s", name ? name : "?");
    /* a key that prints: what is printed on it here, if the page's letters have it */
    if (place > 32 && place < 127) {
        const int k = host_key_print(place);
        if (k > 32 && k < 127) { label[0] = (char)(k >= 'a' && k <= 'z' ? k - 'a' + 'A' : k); label[1] = 0; }
    }
}

/* ---- a controller's buttons and its stick as keys ----
   Every key that went down also comes up again: a menu that keeps the keys held (Screamer 2's)
   had the arrows stuck down -- the gearbox went back to AUTOMATIC as the stick came back to the
   middle, and the menus took keys nobody pressed (Danik, 2026-10-17). */

static int g_down_key[OS_PAD_INPUTS];       /* the key each button went down as */
static int g_stick_held[2];                 /* the arrow the stick holds, across and up-down */

int controls_pad_button(int pad, int input, int down)
{
#define down_key g_down_key
    if (input <= OS_PAD_NONE || pad_on_axis(input) || input >= OS_PAD_INPUTS) return 0;
    if (g_capture) { if (down && !g_captured) g_captured = input; return 0; }
    if (pad_player(pad) > 0) {                   /* (the first player's works the menus) */
        /* the second player's has his own view, and no key to be held: the press is all there is */
        return down && !g_menu && input == OS_PAD_Y ? OS_KEY_VIEW_2 : 0;
    }
    /* (up as the key it went down as, whatever the menu / race state is now) */
    const int key = down ? button_key(input) : down_key[input];
    down_key[input] = down ? key : 0;
    return key;
#undef down_key
}

/* the stick pushed over counts as an arrow held, in menus */
void controls_pad_axis(int pad, int axis, int value, int *up, int *down)
{
#define held g_stick_held
    *up = *down = 0;
    if (g_capture) { capture_axis(pad, axis, value); return; }
    if (pad_player(pad) > 0 || (axis != OS_AXIS_LX && axis != OS_AXIS_LY)) return;
    const int now = value > 16000 ? 1 : value < -16000 ? -1 : 0;
    if (now == g_stick_was[axis]) return;
    g_stick_was[axis] = now;
    *up = held[axis];
    *down = held[axis] = !g_menu || g_rally_menu_bindings || !now ? 0
        : axis == OS_AXIS_LX ? (now > 0 ? OS_KEY_RIGHT : OS_KEY_LEFT) : (now > 0 ? OS_KEY_DOWN : OS_KEY_UP);
#undef held
}

/* THE CONTROLS' STATE (engine/state.h): whether a menu or a race reads them, the keys the
   controller's buttons and stick are held as, and each player's controls from step to step. */
void controls_rules_state_list(os_state *io)
{
    os_state_var(io, g_menu); os_state_var(io, g_start_key); os_state_var(io, g_back_key);
    os_state_var(io, g_stick_was); os_state_var(io, g_down_key); os_state_var(io, g_stick_held);
    os_state_var(io, g_player);
    os_state_var(io, g_rally_custom); os_state_var(io, g_rally_menu_held); os_state_var(io, g_rally_menu_bindings);
    os_state_var(io, g_rally_menu_active); os_state_var(io, g_rally_consumed); os_state_var(io, g_rally_consumed_at);
    os_state_var(io, g_rally_steer);
}
