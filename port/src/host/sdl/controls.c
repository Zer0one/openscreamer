/*
 * controls.c - the six controls of a race, from the keyboard and a game controller.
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
#include "host/control_choice.h"
#include "host/controls.h"
#include "host/sdl/keys.h"
#include "common/series/control_sampler.h"
#include "host/port.h"
#include "host/settings.h"

static void pad_find(void);

/* one player's keys and controller, control by control (accelerate, brake, left, right, gear up,
   gear down) */
typedef struct {
    SDL_GameControllerButton button;       /* a switch; SDL_CONTROLLER_BUTTON_INVALID: none */
    SDL_GameControllerAxis axis;           /* and one side of an axis; SDL_CONTROLLER_AXIS_INVALID: none */
    int side;                              /* +1 / -1 */
} pad_input;
typedef struct {
    SDL_Scancode key[6][2];                /* each control's key, and its twin (the other Ctrl, the number pad) */
    pad_input pad[6];
} controls_bindings;

static controls_bindings g_bind[OS_PLAYERS];
static SDL_GameController *g_pad[OS_PLAYERS];
static int g_players = 1;                  /* how many are read: each has the next controller */
static int g_ready, g_menu = 1;
static rally_control_file g_rally_bindings;
static int g_rally_custom[2], g_rally_menu_held, g_rally_menu_bindings, g_rally_menu_active;
static int g_rally_have_bank, g_rally_menu_device;
static int g_stick_was[2];                 /* the stick as menu arrows: -1 / 0 / +1, across and up-down */
static control_choice g_choice;            /* the launcher's CONTROLS page, as its file has it */
static int g_chosen[OS_PLAYERS];           /* that page has something for this player */
static int g_pads_chosen;                  /* ... and says for one of them which controller he has */
static int g_pads_given;                   /* they have been given out as it says (pads_given) */
static int g_capture, g_captured;          /* the page waits for an input: controls_capture */
static SDL_GameController *g_capture_pad[CHOICE_DEVICES];
static signed char g_capture_was[CHOICE_DEVICES][SDL_CONTROLLER_AXIS_MAX];
static int g_start_key = OS_KEY_RETURN, g_back_key = OS_KEY_ESCAPE;   /* START and BACK (controls_start_back) */

/* a DOS configuration with a joystick in it: that file says which player has which */
static int pads_by_dos(void)
{
    return g_rally_custom[0] || g_rally_custom[1];
}

/* PC keyboard scan code -> SDL's, with the twin of the keys the PC cannot tell apart */
static void scan_to_sdl(int scan, SDL_Scancode out[2])
{
    static const SDL_Scancode row[0x59] = {
        [0x01] = SDL_SCANCODE_ESCAPE, [0x02] = SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4,
        SDL_SCANCODE_5, SDL_SCANCODE_6, SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9, SDL_SCANCODE_0,
        SDL_SCANCODE_MINUS, SDL_SCANCODE_EQUALS, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_TAB,
        [0x10] = SDL_SCANCODE_Q, SDL_SCANCODE_W, SDL_SCANCODE_E, SDL_SCANCODE_R, SDL_SCANCODE_T, SDL_SCANCODE_Y,
        SDL_SCANCODE_U, SDL_SCANCODE_I, SDL_SCANCODE_O, SDL_SCANCODE_P, SDL_SCANCODE_LEFTBRACKET,
        SDL_SCANCODE_RIGHTBRACKET, SDL_SCANCODE_RETURN, SDL_SCANCODE_LCTRL,
        [0x1e] = SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_F, SDL_SCANCODE_G, SDL_SCANCODE_H,
        SDL_SCANCODE_J, SDL_SCANCODE_K, SDL_SCANCODE_L, SDL_SCANCODE_SEMICOLON, SDL_SCANCODE_APOSTROPHE,
        SDL_SCANCODE_GRAVE, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_BACKSLASH,
        [0x2c] = SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_V, SDL_SCANCODE_B, SDL_SCANCODE_N,
        SDL_SCANCODE_M, SDL_SCANCODE_COMMA, SDL_SCANCODE_PERIOD, SDL_SCANCODE_SLASH, SDL_SCANCODE_RSHIFT,
        SDL_SCANCODE_KP_MULTIPLY, SDL_SCANCODE_LALT, SDL_SCANCODE_SPACE, SDL_SCANCODE_CAPSLOCK,
        [0x3b] = SDL_SCANCODE_F1, SDL_SCANCODE_F2, SDL_SCANCODE_F3, SDL_SCANCODE_F4, SDL_SCANCODE_F5,
        SDL_SCANCODE_F6, SDL_SCANCODE_F7, SDL_SCANCODE_F8, SDL_SCANCODE_F9, SDL_SCANCODE_F10,
        [0x47] = SDL_SCANCODE_HOME, SDL_SCANCODE_UP, SDL_SCANCODE_PAGEUP, SDL_SCANCODE_KP_MINUS,
        SDL_SCANCODE_LEFT, SDL_SCANCODE_KP_5, SDL_SCANCODE_RIGHT, SDL_SCANCODE_KP_PLUS, SDL_SCANCODE_END,
        SDL_SCANCODE_DOWN, SDL_SCANCODE_PAGEDOWN, SDL_SCANCODE_INSERT, SDL_SCANCODE_DELETE,
        [0x57] = SDL_SCANCODE_F11, SDL_SCANCODE_F12,
    };
    static const struct { int scan; SDL_Scancode twin; } twins[] = {
        { 0x1d, SDL_SCANCODE_RCTRL }, { 0x38, SDL_SCANCODE_RALT }, { 0x1c, SDL_SCANCODE_KP_ENTER },
        { 0x47, SDL_SCANCODE_KP_7 }, { 0x48, SDL_SCANCODE_KP_8 }, { 0x49, SDL_SCANCODE_KP_9 },
        { 0x4b, SDL_SCANCODE_KP_4 }, { 0x4d, SDL_SCANCODE_KP_6 }, { 0x4f, SDL_SCANCODE_KP_1 },
        { 0x50, SDL_SCANCODE_KP_2 }, { 0x51, SDL_SCANCODE_KP_3 }, { 0x52, SDL_SCANCODE_KP_0 },
        { 0x53, SDL_SCANCODE_KP_PERIOD },
    };
    out[0] = (scan > 0 && scan < 0x59) ? row[scan] : SDL_SCANCODE_UNKNOWN;
    out[1] = SDL_SCANCODE_UNKNOWN;
    for (unsigned i = 0; i < sizeof twins / sizeof twins[0]; i++)
        if (twins[i].scan == scan) out[1] = twins[i].twin;
}

/* the controller's layout, the port's own: control by control */
static const pad_input g_pad_layout[6] = {
    { SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 1 },
    { SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_AXIS_TRIGGERLEFT, 1 },
    { SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_AXIS_LEFTX, -1 },
    { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, SDL_CONTROLLER_AXIS_LEFTX, 1 },
    { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_AXIS_INVALID, 1 },
    { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_AXIS_INVALID, 1 },
};

/* the inputs a page can choose from (control_choice.h) as SDL has them */
static const pad_input g_pad_inputs[OS_PAD_INPUTS] = {
#define BUTTON(b) { SDL_CONTROLLER_BUTTON_##b, SDL_CONTROLLER_AXIS_INVALID, 1 }
#define SIDE(a, s) { SDL_CONTROLLER_BUTTON_INVALID, SDL_CONTROLLER_AXIS_##a, s }
    [OS_PAD_NONE] = { SDL_CONTROLLER_BUTTON_INVALID, SDL_CONTROLLER_AXIS_INVALID, 1 },
    [OS_PAD_A] = BUTTON(A), [OS_PAD_B] = BUTTON(B), [OS_PAD_X] = BUTTON(X), [OS_PAD_Y] = BUTTON(Y),
    [OS_PAD_BACK] = BUTTON(BACK), [OS_PAD_GUIDE] = BUTTON(GUIDE), [OS_PAD_START] = BUTTON(START),
    [OS_PAD_L3] = BUTTON(LEFTSTICK), [OS_PAD_R3] = BUTTON(RIGHTSTICK),
    [OS_PAD_LB] = BUTTON(LEFTSHOULDER), [OS_PAD_RB] = BUTTON(RIGHTSHOULDER),
    [OS_PAD_UP] = BUTTON(DPAD_UP), [OS_PAD_DOWN] = BUTTON(DPAD_DOWN),
    [OS_PAD_LEFT] = BUTTON(DPAD_LEFT), [OS_PAD_RIGHT] = BUTTON(DPAD_RIGHT),
    [OS_PAD_LT] = SIDE(TRIGGERLEFT, 1), [OS_PAD_RT] = SIDE(TRIGGERRIGHT, 1),
    [OS_PAD_LS_LEFT] = SIDE(LEFTX, -1), [OS_PAD_LS_RIGHT] = SIDE(LEFTX, 1),
    [OS_PAD_LS_UP] = SIDE(LEFTY, -1), [OS_PAD_LS_DOWN] = SIDE(LEFTY, 1),
    [OS_PAD_RS_LEFT] = SIDE(RIGHTX, -1), [OS_PAD_RS_RIGHT] = SIDE(RIGHTX, 1),
    [OS_PAD_RS_UP] = SIDE(RIGHTY, -1), [OS_PAD_RS_DOWN] = SIDE(RIGHTY, 1),
#undef BUTTON
#undef SIDE
};

/* DEFCTRL.CFG's keys, for when there is no file: Screamer's one bank, the two of the others */
static const int g_scan_screamer[6] = { 0x48, 0x50, 0x4b, 0x4d, 0x38, 0x1d };
static const int g_scan_rally[2][6] = {
    {0x48, 0x50, 0x4b, 0x4d, 0x36, 0x1d},
    {0x11, 0x2d, 0x1e, 0x20, 0x03, 0x02}
};

/* the keys a game has by itself: its file's `have` banks of records, the older key_ lines of the
   port's settings over the first player's */
static void original_keys(int game, int rec[2][6][7], int have, const char *const key[6], SDL_Scancode out[2][6][2])
{
    const int rally = game == OS_GAME_RALLY;
    memset(out, 0, 2 * sizeof *out);
    for (int i = 0; i < 6; i++) {
        SDL_Scancode *first = out[0][i];
        if (!rally) scan_to_sdl(g_scan_screamer[i], first);
        if (rally) {
            for (int player = 0; player < 2; player++) {
                const int *binding = rec[player][i];
                int scan = g_scan_rally[player][i];
                if (have) scan = binding[0] == 1 && binding[2] != 0 && binding[2] != 2 ? binding[6] : 0;
                scan_to_sdl(scan, out[player][i]);
            }
        }
        if (game == OS_GAME_SCREAMER2) scan_to_sdl(g_scan_rally[1][i], out[1][i]);
        /* a record that is a key, in use, counting on its positive side */
        for (int player = 0; !rally && player < have; player++)
            if (rec[player][i][0] == 1 && rec[player][i][2] == 1 && rec[player][i][5] == 1) {
                SDL_Scancode k[2];
                scan_to_sdl(rec[player][i][6], k);
                if (k[0] != SDL_SCANCODE_UNKNOWN) memcpy(out[player][i], k, sizeof k);
            }
        if (key && key[i] && key[i][0]) {
            SDL_Scancode k = SDL_GetScancodeFromName(key[i]);
            if (k != SDL_SCANCODE_UNKNOWN) { first[0] = k; first[1] = SDL_SCANCODE_UNKNOWN; }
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
    SDL_Scancode all[2][6][2];
    FILE *f = os_game_config_open(game, "CONTROLS.CFG");
    if (!f) f = os_game_config_open(game, "DEFCTRL.CFG");
    if (f) { have = read_banks(game, f, rec); fclose(f); }
    cfg_key_names(game, word);
    for (int k = 0; k < 6; k++) key[k] = word[k];
    original_keys(game, rec, have, key, all);
    for (int k = 0; k < 2; k++) place[k] = os_place_of(all[player][control][k]);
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
    SDL_Scancode own[2][6][2];
    for (int p = 0; p < 2; p++) for (int i = 0; i < 6; i++) memcpy(own[p][i], g_bind[p].key[i], sizeof own[p][i]);
    for (int p = 0; p < 2; p++) {
        g_chosen[p] = choice_touched(&g_choice, p);
        g_pads_chosen |= g_choice.which[p] != CHOICE_PAD_AUTOMATIC;
        for (int i = 0; i < 6 && rally && g_chosen[p] && g_rally_custom[p]; i++) {
            rally_binding *b = &g_rally_bindings.bank[p][i];
            if (b->enabled != 1 || (b->kind != 0 && b->kind != 2)) continue;
            *b = (rally_binding){ .enabled = 1, .kind = 1, .polarity = 1, .value = g_scan_rally[p][i] };
            scan_to_sdl(b->value, own[p][i]);
        }
        if (g_chosen[p]) g_rally_custom[p] = 0;
        /* (Screamer has one player, who may have changed places with the second of the other two) */
        if (os_game() == OS_GAME_SCREAMER && p == 1) for (int i = 0; i < 6; i++) scan_to_sdl(g_scan_rally[1][i], own[1][i]);
    }
    for (int p = 0; p < 2; p++)
        for (int i = 0; i < 6 && g_chosen[p] && !(p == 1 && os_game() == OS_GAME_SCREAMER); i++) {
            const int k = g_choice.key[p][i], b = g_choice.pad[p][i];
            SDL_Scancode *to = g_bind[p].key[i];
            if (k < 0) memcpy(to, own[CHOICE_PLAYER_OF(k)][CHOICE_CONTROL_OF(k)], 2 * sizeof *to);
            else { to[0] = sdl_place_of(k); to[1] = SDL_SCANCODE_UNKNOWN; }
            g_bind[p].pad[i] = b < 0 ? g_pad_layout[CHOICE_CONTROL_OF(b)] : g_pad_inputs[b];
        }
    g_pads_given = 0;
    if (were_chosen && !g_pads_chosen)                       /* in the order they were connected again */
        for (int p = 0; p < OS_PLAYERS; p++) if (g_pad[p]) { SDL_GameControllerClose(g_pad[p]); g_pad[p] = NULL; }
}

void controls_init(const char *const key[6])
{
    const int rally = os_game() == OS_GAME_RALLY;
    int rec[2][6][7];
    int have = 0;
    SDL_Scancode keys[2][6][2];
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
    original_keys(os_game(), rec, have, key, keys);
    for (int p = 0; p < 2; p++) memcpy(g_bind[p].key, keys[p], sizeof keys[p]);
    choice_apply();
    if (rally) {
        /* 0x2a374 reads 160 bytes. The menu dispatcher tests +0x98.
         * Standalone installs made from the CD can omit the setup output. */
        int32_t enabled = 1;
        FILE *setup = os_config_open("SETUP.CFG");
        if (setup) {
            if (fseek(setup, 0x98, SEEK_SET) || fread(&enabled, sizeof enabled, 1, setup) != 1)
                enabled = 1;
            fclose(setup);
        }
        g_rally_menu_device = enabled != 0;
    }
    if (pads_by_dos() || g_pads_chosen) pad_find();
    g_ready = 1;
}

const char *controls_key_name(int i)
{
    return SDL_GetScancodeName(g_bind[0].key[i][0]);
}

/* the player who has this controller, or -1 */
static int pad_player(SDL_JoystickID id)
{
    for (int p = 0; p < OS_PLAYERS; p++)
        if (g_pad[p] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_pad[p])) == id) return p;
    return -1;
}

static int pads_wanted(void)
{
    return pads_by_dos() ? 2 : g_players;
}

static int pads_ready(void)
{
    return SDL_WasInit(SDL_INIT_GAMECONTROLLER) || SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0;
}

/* the controllers there are, in the order they were connected, and SDL's number of each */
static int devices(control_device *d, int index[CHOICE_DEVICES])
{
    int n = 0;
    if (!pads_ready()) return 0;
    for (int i = 0; i < SDL_NumJoysticks() && n < CHOICE_DEVICES; i++) {
        if (!SDL_IsGameController(i)) continue;
        const char *name = SDL_GameControllerNameForIndex(i), *serial = NULL;
        SDL_GameController *open = SDL_GameControllerOpen(i);
        memset(&d[n], 0, sizeof d[n]);
        SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i), d[n].kind, sizeof d[n].kind);
#if SDL_VERSION_ATLEAST(2, 0, 14)
        if (open) serial = SDL_GameControllerGetSerial(open);
#endif
        /* (one word: it is one in the file) */
        for (int k = 0; serial && serial[k] && k < (int)sizeof d[n].serial - 1; k++) d[n].serial[k] = serial[k] > ' ' ? serial[k] : '_';
        snprintf(d[n].name, sizeof d[n].name, "%s", name ? name : "CONTROLLER");
        if (open) SDL_GameControllerClose(open);
        index[n++] = i;
    }
    return n;
}

int controls_devices(control_device *d)
{
    int index[CHOICE_DEVICES];
    return devices(d, index);
}

/* The controllers as the CONTROLS page gives them.  Asked at every look for events while one is
   missing: only what has come or gone since is worth the work. */
static void pads_given(void)
{
    static int seen = -1, wanted;
    static control_choice of;
    if (g_pads_given && seen == SDL_NumJoysticks() && wanted == pads_wanted() && !memcmp(&of, &g_choice, sizeof of)) return;
    control_device d[CHOICE_DEVICES];
    int index[CHOICE_DEVICES], had[OS_PLAYERS], whose[OS_PLAYERS];
    SDL_GameController *now[OS_PLAYERS];
    const int n = devices(d, index);
    g_pads_given = 1; seen = SDL_NumJoysticks(); wanted = pads_wanted(); of = g_choice;
    for (int p = 0; p < OS_PLAYERS; p++) {
        had[p] = -1;
        for (int i = 0; i < n; i++) if (pad_player(SDL_JoystickGetDeviceInstanceID(index[i])) == p) had[p] = i;
    }
    choice_share(&g_choice, d, n, wanted, had, whose);
    for (int p = 0; p < OS_PLAYERS; p++) now[p] = whose[p] >= 0 ? SDL_GameControllerOpen(index[whose[p]]) : NULL;
    for (int p = 0; p < OS_PLAYERS; p++) { if (g_pad[p]) SDL_GameControllerClose(g_pad[p]); g_pad[p] = now[p]; }
}

static void pad_find(void)
{
    if (!pads_ready()) return;
    if (g_pads_chosen) { pads_given(); return; }
    for (int p = 0; p < pads_wanted(); p++)
        for (int i = 0; !g_pad[p] && i < SDL_NumJoysticks(); i++)
            if (SDL_IsGameController(i) && pad_player(SDL_JoystickGetDeviceInstanceID(i)) < 0) g_pad[p] = SDL_GameControllerOpen(i);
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
    const SDL_GameControllerButton b = g_bind[player].pad[control].button;
    return b != SDL_CONTROLLER_BUTTON_INVALID && SDL_GameControllerGetButton(g_pad[player], b);
}

/* how far a control's axis is over to its side, as SDL has it: 0 .. 32768 */
static int pad_side(int player, int control)
{
    const pad_input *in = &g_bind[player].pad[control];
    if (in->axis == SDL_CONTROLLER_AXIS_INVALID) return 0;
    const int v = SDL_GameControllerGetAxis(g_pad[player], in->axis) * in->side;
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
    SDL_GameControllerUpdate();
    for (int k = 0; k < 6; k++)
        sw[k] = pad_button(player, k) | (k == 2 || k == 3 ? pad_side(player, k) > 16000 : player_axis(pad_side(player, k)) > 0x1ff);
    return 1;
}

/* the game controller's two motors, 0..1 each (the heavy one, the light one).
   Called every picture: the controller is only told when the strength has
   changed, or to keep it going. */
void controls_rumble(float low, float high)
{
    static int was_low = -1, was_high = -1;
    static Uint32 told;
    int l = low <= 0.0f ? 0 : low >= 1.0f ? 65535 : (int)(low * 65535.0f);
    int h = high <= 0.0f ? 0 : high >= 1.0f ? 65535 : (int)(high * 65535.0f);
    l &= ~0x7ff; h &= ~0x7ff;                    /* (32 steps: no need to tell it of less) */
    if (!g_pad[0]) { was_low = was_high = -1; return; }
    Uint32 now = SDL_GetTicks();
    if (l == was_low && h == was_high && (!(l | h) || now - told < 300)) return;
    SDL_GameControllerRumble(g_pad[0], (Uint16)l, (Uint16)h, 1000);
    was_low = l; was_high = h; told = now;
}

static int key_down(const Uint8 *keys, const SDL_Scancode key[2])
{
    return (key[0] != SDL_SCANCODE_UNKNOWN && keys[key[0]])
        || (key[1] != SDL_SCANCODE_UNKNOWN && keys[key[1]]);
}

/* DOSBox-X's untimed gameport counts 0..128 reads. The original timer
 * consumes two reads after OUT before starting its counter (0x40091). */
static int rally_pad_ticks(int port, int axis, int *ticks)
{
    if (!g_pad[0] || port != 0x201) return 0;
    SDL_GameController *pad = axis >= 2 && g_pad[1] ? g_pad[1] : g_pad[0];
    static const SDL_GameControllerAxis axes[] = {SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY,
                                                 SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY};
    int value = SDL_GameControllerGetAxis(pad, axes[pad == g_pad[1] ? axis-2 : axis]);
    int count = (value + 32768) / 512;
    *ticks = count > 2 ? count-2 : 0;
    return 1;
}

static int rally_pad_buttons(int port)
{
    if (!g_pad[0] || port != 0x201) return 0;
    SDL_GameController *second = g_pad[1] ? g_pad[1] : g_pad[0];
    return SDL_GameControllerGetButton(g_pad[0], SDL_CONTROLLER_BUTTON_A)
        | (SDL_GameControllerGetButton(g_pad[0], SDL_CONTROLLER_BUTTON_B) << 1)
        | (SDL_GameControllerGetButton(second, g_pad[1] ? SDL_CONTROLLER_BUTTON_A : SDL_CONTROLLER_BUTTON_X) << 2)
        | (SDL_GameControllerGetButton(second, g_pad[1] ? SDL_CONTROLLER_BUTTON_B : SDL_CONTROLLER_BUTTON_Y) << 3);
}

static float rally_pedal(int word, int polarity)
{
    if ((word < 0 ? -1 : 1) != polarity) return 0;
    return fminf(1, fabsf((float)word) / 1023.f);
}

static void rally_custom_input(int player, player_input *me, controls_state *out, const Uint8 *keyboard)
{
    static const rally_gameport device = {rally_pad_ticks, rally_pad_buttons};
    const rally_binding *bank = g_rally_bindings.bank[player];
    int32_t *words = me->words;
    int pressed[6];
    for (int i = 0; i < 6; ++i) pressed[i] = key_down(keyboard, g_bind[player].key[i]);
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

void controls_rally_menu_bindings(int on)
{
    g_rally_menu_active = on;
    g_rally_menu_bindings = on && g_rally_custom[0];
    g_rally_menu_held = 0;
}

static const struct { unsigned mask; int key; } g_rally_commands[] = {
    {32, OS_KEY_ESCAPE}, {16, OS_KEY_RETURN}, {2, OS_KEY_DOWN}, {1, OS_KEY_UP},
    {4, OS_KEY_LEFT}, {8, OS_KEY_RIGHT}, {64, OS_KEY_BACKSPACE}
};
#define RALLY_COMMANDS (sizeof g_rally_commands / sizeof *g_rally_commands)

/* The arrows a result page has used (rally_consume_arrow), and when: what was
   in the event queue already had set its byte before the page cleared it. */
static unsigned g_rally_consumed;
static Uint32 g_rally_consumed_at;

static unsigned rally_command(int key)
{
    for (unsigned i = 0; i < RALLY_COMMANDS; ++i)
        if (g_rally_commands[i].key == key) return g_rally_commands[i].mask;
    return key == OS_KEY_KP_ENTER ? 16 : 0;
}

void controls_rally_consume(int key)
{
    rally_consume_arrow(rally_command(key), &g_rally_consumed);
    g_rally_consumed_at = SDL_GetTicks();
}

static void rally_make(const SDL_Event *ev)
{
    if (ev->type == SDL_KEYDOWN && SDL_TICKS_PASSED(ev->key.timestamp, g_rally_consumed_at + 1))
        g_rally_consumed &= ~rally_command(os_key_of(ev->key.keysym.sym));
}

int controls_rally_menu_key(player_input *me, int event, int allow_accelerator)
{
    if (!g_rally_menu_active || event == OS_KEY_F10 || event == OS_KEY_F11) return event;
    const Uint8 *keyboard = SDL_GetKeyboardState(NULL);
    controls_state sampled;
    const rally_binding *bank = g_rally_have_bank && g_rally_menu_device ? g_rally_bindings.bank[0] : NULL;
    if (bank) rally_custom_input(0, me, &sampled, keyboard);
    unsigned keys = rally_command(event);
    for (unsigned i = 0; i < RALLY_COMMANDS; ++i)
        if (keyboard[SDL_GetScancodeFromKey(sdl_key_of(g_rally_commands[i].key))]) keys |= g_rally_commands[i].mask;
    if (keyboard[SDL_SCANCODE_KP_ENTER]) keys |= 16;
    keys = rally_live_keys(keys, &g_rally_consumed);
    if (rally_command(event) & g_rally_consumed) event = 0;
    int mask = rally_navigation_mask(bank, me->words, keys,
                                     allow_accelerator, &g_rally_menu_held);
    for (unsigned i = 0; i < RALLY_COMMANDS; ++i)
        if (mask == (int)g_rally_commands[i].mask) return g_rally_commands[i].key;
    return keys || g_rally_menu_held ? 0 : event;
}

static int key_free(SDL_Scancode key)
{
    for (int p = 0; p < g_players; p++)
        for (int i = 0; i < 6; i++)
            if (g_bind[p].key[i][0] == key) return 0;
    return 1;
}

/* what a player holds now: the keys, and the controller with them */
static void host_sample(int player, player_sample *now)
{
    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    const controls_bindings *b = &g_bind[player];
    int *sw = now->held;
    *now = (player_sample){ 0 };
    for (int i = 0; i < 6; i++) sw[i] = key_down(keys, b->key[i]);
    /* A and Z as well, when they are nobody's: Alt is a poor gear lever under a window manager */
    if (player == 0 && os_game() != OS_GAME_RALLY) {
        if (keys[SDL_SCANCODE_A] && key_free(SDL_SCANCODE_A)) sw[4] = 1;
        if (keys[SDL_SCANCODE_Z] && key_free(SDL_SCANCODE_Z)) sw[5] = 1;
    }
    if (g_pad[player] && (player == 0 || !pads_by_dos() || g_chosen[player])) {
        for (int i = 0; i < 6; i++) sw[i] |= pad_button(player, i);
        for (int i = 4; i < 6; i++) sw[i] |= player_axis(pad_side(player, i)) > 0x1ff;     /* (a gear on a trigger) */
        now->stick = player_axis(pad_side(player, 3)) - player_axis(pad_side(player, 2));
        now->gas   = player_axis(pad_side(player, 0));
        now->stop  = player_axis(pad_side(player, 1));
    }
    /* OS_PADTEST="stick,right trigger,left trigger" (SDL's raw numbers, +-32767):
       a controller that is not there, held so -- I have no hands to hold one */
    if (player == 0 && getenv("OS_PADTEST")) {
        int v[3] = { 0, 0, 0 };
        sscanf(getenv("OS_PADTEST"), "%d,%d,%d", &v[0], &v[1], &v[2]);
        now->stick = player_axis(v[0]); now->gas = player_axis(v[1]); now->stop = player_axis(v[2]);
    }
}

void controls_held(int player, int sw[6])
{
    player_sample now;
    int pad[6];
    if (!g_ready) controls_init(NULL);
    player_joins(player);
    host_sample(player, &now);
    for (int k = 0; k < 6; k++) sw[k] = now.held[k];
    if (controls_pad(player, pad)) for (int k = 0; k < 6; k++) sw[k] |= pad[k];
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
        rally_custom_input(player, me, out, SDL_GetKeyboardState(NULL));
        me->sampled_kind_plus_one = g_rally_bindings.bank[player][2].kind + 1;
        return;
    }
    player_sample now;
    host_sample(player, &now);
    player_step(me, &now, out);
}

static int as_key(SDL_Event *ev, SDL_Keycode sym, int down)
{
    Uint32 stamp = ev->common.timestamp;
    memset(ev, 0, sizeof *ev);
    ev->type = down ? SDL_KEYDOWN : SDL_KEYUP;
    ev->key.timestamp = stamp;
    ev->key.state = down ? SDL_PRESSED : SDL_RELEASED;
    ev->key.keysym.sym = sym;
    ev->key.keysym.scancode = SDL_GetScancodeFromKey(sym);
    return 1;
}

/* the key a controller button is, here (0: none) */
static SDL_Keycode button_key(int button)
{
    if (!g_menu && !g_pad[1] && (g_rally_custom[0] || g_rally_custom[1]) &&
        (button == SDL_CONTROLLER_BUTTON_X || button == SDL_CONTROLLER_BUTTON_Y)) {
        const int bit = button == SDL_CONTROLLER_BUTTON_X ? 4 : 8;
        for (int p = 0; p < 2; ++p)
            for (int i = 0; i < 6; ++i) {
                const rally_binding *b = &g_rally_bindings.bank[p][i];
                if (b->enabled == 1 && (b->kind == 0 || b->kind == 2) && b->axis_binding != 1 &&
                    (unsigned)b->slot < 10 && g_rally_bindings.port[b->slot] == 0x201 && (b->value & bit)) return 0;
            }
    }
    if (g_menu && g_rally_menu_bindings && button != SDL_CONTROLLER_BUTTON_START &&
        button != SDL_CONTROLLER_BUTTON_BACK) return 0;
    switch (button) {
    case SDL_CONTROLLER_BUTTON_START: return sdl_key_of(g_start_key);
    case SDL_CONTROLLER_BUTTON_BACK:  return sdl_key_of(g_back_key);
    case SDL_CONTROLLER_BUTTON_Y:     return g_menu ? 0 : SDLK_c;
    case SDL_CONTROLLER_BUTTON_X:     return g_menu ? 0 : SDLK_m;
    default: break;
    }
    if (!g_menu) return 0;
    switch (button) {
    case SDL_CONTROLLER_BUTTON_A:          return SDLK_RETURN;
    case SDL_CONTROLLER_BUTTON_B:          return SDLK_ESCAPE;
    case SDL_CONTROLLER_BUTTON_DPAD_UP:    return SDLK_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:  return SDLK_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:  return SDLK_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return SDLK_RIGHT;
    default: return 0;
    }
}

/* ---- the CONTROLS page waits for an input: any controller's ---- */

void controls_capture(int on)
{
    if (on == g_capture) return;
    g_capture = on; g_captured = 0;
    for (int i = 0; i < CHOICE_DEVICES; i++) {
        if (g_capture_pad[i]) SDL_GameControllerClose(g_capture_pad[i]);
        g_capture_pad[i] = NULL;
        if (!on || !pads_ready() || i >= SDL_NumJoysticks() || !SDL_IsGameController(i)) continue;
        g_capture_pad[i] = SDL_GameControllerOpen(i);
        /* (what is held over already is not an answer until it has been let go) */
        for (int a = 0; g_capture_pad[i] && a < SDL_CONTROLLER_AXIS_MAX; a++) {
            const int v = SDL_GameControllerGetAxis(g_capture_pad[i], (SDL_GameControllerAxis)a);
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

static void capture_event(const SDL_Event *ev)
{
    int side = 0, axis = SDL_CONTROLLER_AXIS_INVALID;
    if (ev->type == SDL_CONTROLLERAXISMOTION) {
        axis = ev->caxis.axis;
        const int v = ev->caxis.value, now = v > 16000 ? 1 : v < -16000 ? -1 : v > 8000 || v < -8000 ? 2 : 0;
        int pad = 0;
        while (pad < CHOICE_DEVICES && !(g_capture_pad[pad] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_capture_pad[pad])) == ev->caxis.which)) pad++;
        if (pad == CHOICE_DEVICES || axis >= SDL_CONTROLLER_AXIS_MAX || now == 2) return;
        /* (the menus' arrows start again from where the stick is left) */
        if (pad_player(ev->caxis.which) == 0 && axis <= SDL_CONTROLLER_AXIS_LEFTY) g_stick_was[axis] = now;
        if (now == g_capture_was[pad][axis]) return;
        g_capture_was[pad][axis] = (signed char)now;
        side = now;
        if (!side) return;
    } else if (ev->type != SDL_CONTROLLERBUTTONDOWN) return;
    for (int i = 1; i < OS_PAD_INPUTS && !g_captured; i++)
        if (side ? (int)g_pad_inputs[i].axis == axis && g_pad_inputs[i].side == side : (int)g_pad_inputs[i].button == ev->cbutton.button) g_captured = i;
}

int controls_original_pad(int control, int input)
{
    const pad_input *own = &g_pad_layout[control], *in = &g_pad_inputs[input];
    const int two = own->button != SDL_CONTROLLER_BUTTON_INVALID && own->axis != SDL_CONTROLLER_AXIS_INVALID;
    const int is = in->button != SDL_CONTROLLER_BUTTON_INVALID ? in->button == own->button : in->axis == own->axis && in->side == own->side;
    return !is ? 0 : two ? 1 : 2;
}

void controls_key_label(int place, char label[8])
{
    const char *name = choice_key_name(place);
    snprintf(label, 8, "%s", name ? name : "?");
    /* a key that prints: what is printed on it here, if the page's letters have it */
    if (place > 32 && place < 127) {
        SDL_Keycode k = SDL_GetKeyFromScancode(sdl_place_of(place));
        if (k > 32 && k < 127) { label[0] = (char)(k >= 'a' && k <= 'z' ? k - 'a' + 'A' : k); label[1] = 0; }
    }
}

/* Buttons and the stick come as keys, and every key that went down also comes
   up again: a menu that keeps the keys held (Screamer 2's) had the arrows
   stuck down -- the gearbox went back to AUTOMATIC as the stick came back to
   the middle, and the menus took keys nobody pressed (Danik, 2026-10-17). */
static int poll_controls(SDL_Event *ev)
{
    static SDL_Keycode down_key[SDL_CONTROLLER_BUTTON_MAX], pending;
    if (!g_pad[0]) pad_find();
    if (pending) {                               /* (the stick straight across: the new arrow after the old one's release) */
        const SDL_Keycode k = pending;
        pending = 0;
        return as_key(ev, k, 1);
    }
    while (SDL_PollEvent(ev)) {
        switch (ev->type) {
        case SDL_CONTROLLERDEVICEADDED:
            if (g_pads_chosen) { g_pads_given = 0; pad_find(); continue; }
            for (int p = 0; p < pads_wanted(); p++)
                if (!g_pad[p] && pad_player(SDL_JoystickGetDeviceInstanceID(ev->cdevice.which)) < 0) g_pad[p] = SDL_GameControllerOpen(ev->cdevice.which);
            continue;
        case SDL_CONTROLLERDEVICEREMOVED: {
            int p = pad_player(ev->cdevice.which);
            if (p < 0) continue;
            SDL_GameControllerClose(g_pad[p]);
            if (g_pads_chosen) { g_pad[p] = NULL; g_pads_given = 0; pad_find(); continue; }
            for (; p < OS_PLAYERS - 1; p++) g_pad[p] = g_pad[p + 1];      /* (the next players' move up) */
            g_pad[OS_PLAYERS - 1] = NULL;
            continue;
        }
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP: {
            const int b = ev->cbutton.button, down = ev->type == SDL_CONTROLLERBUTTONDOWN;
            if (g_capture) { capture_event(ev); continue; }
            if (pad_player(ev->cbutton.which) > 0) continue;      /* (the first player's works the menus) */
            if (b < 0 || b >= SDL_CONTROLLER_BUTTON_MAX) return 1;
            /* (up as the key it went down as, whatever the menu / race state is now) */
            const SDL_Keycode k = down ? button_key(b) : down_key[b];
            if (down) down_key[b] = k;
            else down_key[b] = 0;
            if (k) return as_key(ev, k, down);
            if (down) continue;
            return 1;                            /* (a button up that made no key: as it is) */
        }
        case SDL_CONTROLLERAXISMOTION: {
            /* the stick pushed over counts as an arrow held, in menus */
            static SDL_Keycode held[2];
            if (g_capture) { capture_event(ev); continue; }
            if (pad_player(ev->caxis.which) > 0) continue;
            int ax = ev->caxis.axis == SDL_CONTROLLER_AXIS_LEFTX ? 0 : ev->caxis.axis == SDL_CONTROLLER_AXIS_LEFTY ? 1 : -1;
            if (ax < 0) continue;
            int now = ev->caxis.value > 16000 ? 1 : ev->caxis.value < -16000 ? -1 : 0;
            if (now == g_stick_was[ax]) continue;
            g_stick_was[ax] = now;
            const SDL_Keycode k = !g_menu || g_rally_menu_bindings || !now ? 0 : ax == 0 ? (now > 0 ? SDLK_RIGHT : SDLK_LEFT) : (now > 0 ? SDLK_DOWN : SDLK_UP);
            const SDL_Keycode was = held[ax];
            held[ax] = k;
            if (was) { pending = k; return as_key(ev, was, 0); }
            if (k) return as_key(ev, k, 1);
            continue;
        }
        default: return 1;
        }
    }
    return 0;
}

int controls_poll(SDL_Event *ev)
{
    const int got = poll_controls(ev);
    if (got) rally_make(ev);
    return got;
}
