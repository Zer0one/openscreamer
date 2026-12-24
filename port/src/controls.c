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
 */
#include <stdio.h>
#include <string.h>
#include "controls.h"
#include "rally_control_sampler.h"
#ifdef MISTER_HYBRID
#include "mister.h"
#endif
#include "port.h"

static void pad_find(void);

/* one player's keys and controller, control by control (accelerate, brake, left, right, gear up,
   gear down) */
typedef struct {
    SDL_Scancode key[6][2];                /* each control's key, and its twin (the other Ctrl, the number pad) */
    SDL_GameControllerButton button[6];
    SDL_GameControllerAxis steer, gas, stop;
} controls_bindings;

static controls_bindings g_bind[OS_PLAYERS];
static SDL_GameController *g_pad[OS_PLAYERS];
static int g_players = 1;                  /* how many are read: each has the next controller */
static int g_ready, g_menu = 1;
static rally_control_file g_rally_bindings;
static int g_rally_custom[2], g_rally_menu_held, g_rally_menu_bindings, g_rally_menu_active;
static int g_rally_have_bank, g_rally_menu_device;
static int g_stick_was[2];                 /* the stick as menu arrows: -1 / 0 / +1, across and up-down */
static SDL_Keycode g_start_key = SDLK_RETURN, g_back_key = SDLK_ESCAPE;   /* START and BACK (controls_start_back) */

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

/* the controller's layout, the port's own */
static void pad_layout(controls_bindings *b)
{
    static const SDL_GameControllerButton button[6] = {
        SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
        SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_LEFTSHOULDER };
    memcpy(b->button, button, sizeof button);
    b->steer = SDL_CONTROLLER_AXIS_LEFTX;
    b->gas = SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
    b->stop = SDL_CONTROLLER_AXIS_TRIGGERLEFT;
}

void controls_init(const char *const key[6])
{
    /* DEFCTRL.CFG's six, for when there is no file */
    static const int def[6] = { 0x48, 0x50, 0x4b, 0x4d, 0x38, 0x1d };
    const int rally = os_game() == OS_GAME_RALLY;
    /* Rally's STARTL 0x29c24 reads two consecutive six-record keyboard/joystick banks; Screamer 2's
       file has the same two, Screamer's one. */
    static const int rally_defaults[2][6] = {
        {0x48, 0x50, 0x4b, 0x4d, 0x36, 0x1d},
        {0x11, 0x2d, 0x1e, 0x20, 0x03, 0x02}
    };
    int rec[2][6][7];
    int have = 0;
    FILE *f = os_config_open("CONTROLS.CFG");
    if (!f) f = os_config_open("DEFCTRL.CFG");
    g_rally_have_bank = g_rally_menu_active = g_rally_menu_held = g_rally_menu_bindings = 0;
    memset(g_rally_custom, 0, sizeof g_rally_custom);
    g_players = 1;
    memset(g_bind, 0, sizeof g_bind);
    for (int p = 0; p < OS_PLAYERS; p++) pad_layout(&g_bind[p]);
    if (f) {
        have = (int)fread(rec, sizeof rec[0], os_game() == OS_GAME_SCREAMER ? 1 : 2, f);
        if (rally && have < 2) have = 0;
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
    for (int i = 0; i < 6; i++) {
        SDL_Scancode *first = g_bind[0].key[i];
        if (!rally) scan_to_sdl(def[i], first);
        if (rally) {
            for (int player = 0; player < 2; player++) {
                const int *binding = rec[player][i];
                int scan = rally_defaults[player][i];
                if (have) scan = binding[0] == 1 && binding[2] != 0 && binding[2] != 2 ? binding[6] : 0;
                scan_to_sdl(scan, g_bind[player].key[i]);
            }
        }
        if (os_game() == OS_GAME_SCREAMER2) scan_to_sdl(rally_defaults[1][i], g_bind[1].key[i]);
        /* a record that is a key, in use, counting on its positive side */
        for (int player = 0; !rally && player < have; player++)
            if (rec[player][i][0] == 1 && rec[player][i][2] == 1 && rec[player][i][5] == 1) {
                SDL_Scancode k[2];
                scan_to_sdl(rec[player][i][6], k);
                if (k[0] != SDL_SCANCODE_UNKNOWN) memcpy(g_bind[player].key[i], k, sizeof k);
            }
        if (key && key[i] && key[i][0]) {
            SDL_Scancode k = SDL_GetScancodeFromName(key[i]);
            if (k != SDL_SCANCODE_UNKNOWN) { first[0] = k; first[1] = SDL_SCANCODE_UNKNOWN; }
            else fprintf(stderr, "openscreamer.cfg: no key is called \"%s\"\n", key[i]);
        }
    }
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
    if (pads_by_dos()) pad_find();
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

static void pad_find(void)
{
#ifdef MISTER_HYBRID
    mister_pad_mapping();                               /* MISTER: the core's joystick as a game controller */
#endif
    if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER) && SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) return;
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
void controls_start_back(SDL_Keycode start, SDL_Keycode back) { g_start_key = start; g_back_key = back; }

static int pad_button(int player, int control) { return SDL_GameControllerGetButton(g_pad[player], g_bind[player].button[control]); }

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
    const controls_bindings *b = &g_bind[player];
    const int x = SDL_GameControllerGetAxis(g_pad[player], b->steer);
    for (int k = 0; k < 6; k++) sw[k] = pad_button(player, k);
    sw[0] |= player_axis(SDL_GameControllerGetAxis(g_pad[player], b->gas)) > 0x1ff;
    sw[1] |= player_axis(SDL_GameControllerGetAxis(g_pad[player], b->stop)) > 0x1ff;
    sw[2] |= x < -16000;
    sw[3] |= x > 16000;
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

static const struct { unsigned mask; SDL_Keycode key; } g_rally_commands[] = {
    {32, SDLK_ESCAPE}, {16, SDLK_RETURN}, {2, SDLK_DOWN}, {1, SDLK_UP},
    {4, SDLK_LEFT}, {8, SDLK_RIGHT}, {64, SDLK_BACKSPACE}
};
#define RALLY_COMMANDS (sizeof g_rally_commands / sizeof *g_rally_commands)

/* The arrows a result page has used (rally_consume_arrow), and when: what was
   in the event queue already had set its byte before the page cleared it. */
static unsigned g_rally_consumed;
static Uint32 g_rally_consumed_at;

static unsigned rally_command(SDL_Keycode key)
{
    for (unsigned i = 0; i < RALLY_COMMANDS; ++i)
        if (g_rally_commands[i].key == key) return g_rally_commands[i].mask;
    return key == SDLK_KP_ENTER ? 16 : 0;
}

void controls_rally_consume(SDL_Keycode key)
{
    rally_consume_arrow(rally_command(key), &g_rally_consumed);
    g_rally_consumed_at = SDL_GetTicks();
}

static void rally_make(const SDL_Event *ev)
{
    if (ev->type == SDL_KEYDOWN && SDL_TICKS_PASSED(ev->key.timestamp, g_rally_consumed_at + 1))
        g_rally_consumed &= ~rally_command(ev->key.keysym.sym);
}

SDL_Keycode controls_rally_menu_key(player_input *me, SDL_Keycode event, int allow_accelerator)
{
    if (!g_rally_menu_active || event == SDLK_F10 || event == SDLK_F11) return event;
    const Uint8 *keyboard = SDL_GetKeyboardState(NULL);
    controls_state sampled;
    const rally_binding *bank = g_rally_have_bank && g_rally_menu_device ? g_rally_bindings.bank[0] : NULL;
    if (bank) rally_custom_input(0, me, &sampled, keyboard);
    unsigned keys = rally_command(event);
    for (unsigned i = 0; i < RALLY_COMMANDS; ++i)
        if (keyboard[SDL_GetScancodeFromKey(g_rally_commands[i].key)]) keys |= g_rally_commands[i].mask;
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
    if (g_pad[player] && (player == 0 || !pads_by_dos())) {
        for (int i = 0; i < 6; i++) sw[i] |= pad_button(player, i);
        now->stick = player_axis(SDL_GameControllerGetAxis(g_pad[player], b->steer));
        now->gas   = player_axis(SDL_GameControllerGetAxis(g_pad[player], b->gas));
        now->stop  = player_axis(SDL_GameControllerGetAxis(g_pad[player], b->stop));
    }
    /* OS_PADTEST="stick,right trigger,left trigger" (SDL's raw numbers, +-32767):
       a controller that is not there, held so -- I have no hands to hold one */
    if (player == 0 && getenv("OS_PADTEST")) {
        int v[3] = { 0, 0, 0 };
        sscanf(getenv("OS_PADTEST"), "%d,%d,%d", &v[0], &v[1], &v[2]);
        now->stick = player_axis(v[0]); now->gas = player_axis(v[1]); now->stop = player_axis(v[2]);
    }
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
    case SDL_CONTROLLER_BUTTON_START: return g_start_key;
    case SDL_CONTROLLER_BUTTON_BACK:  return g_back_key;
    case SDL_CONTROLLER_BUTTON_Y:     return g_menu ? 0 : SDLK_c;
    case SDL_CONTROLLER_BUTTON_X:     return g_menu ? 0 : SDLK_m;
    default: break;
    }
    if (!g_menu) return 0;
    switch (button) {
#ifdef MISTER_HYBRID
    /* MISTER: in menus the OSD's Menu OK / Menu Back, which the core's
       joystick has as two buttons of their own (mister.c) */
    case SDL_CONTROLLER_BUTTON_LEFTSTICK:  return SDLK_RETURN;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return SDLK_ESCAPE;
    case SDL_CONTROLLER_BUTTON_MISC1:      return SDLK_RETURN;    /* (the core's own Menu OK / Back buttons) */
    case SDL_CONTROLLER_BUTTON_PADDLE1:    return SDLK_ESCAPE;
#else
    case SDL_CONTROLLER_BUTTON_A:          return SDLK_RETURN;
    case SDL_CONTROLLER_BUTTON_B:          return SDLK_ESCAPE;
#endif
    case SDL_CONTROLLER_BUTTON_DPAD_UP:    return SDLK_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:  return SDLK_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:  return SDLK_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return SDLK_RIGHT;
    default: return 0;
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
            for (int p = 0; p < pads_wanted(); p++)
                if (!g_pad[p] && pad_player(SDL_JoystickGetDeviceInstanceID(ev->cdevice.which)) < 0) g_pad[p] = SDL_GameControllerOpen(ev->cdevice.which);
            continue;
        case SDL_CONTROLLERDEVICEREMOVED: {
            int p = pad_player(ev->cdevice.which);
            if (p < 0) continue;
            SDL_GameControllerClose(g_pad[p]);
            for (; p < OS_PLAYERS - 1; p++) g_pad[p] = g_pad[p + 1];      /* (the next players' move up) */
            g_pad[OS_PLAYERS - 1] = NULL;
            continue;
        }
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP: {
            const int b = ev->cbutton.button, down = ev->type == SDL_CONTROLLERBUTTONDOWN;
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
