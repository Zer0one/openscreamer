/*
 * controls.c - the car's controls (host/controls.h), by a Libretro frontend.
 *
 * STAGE C0 HAS THE DEFAULTS ONLY.  The keys are DEFCTRL.CFG's for Screamer (the arrows, Alt and
 * Ctrl for the gears, A and Z beside them); the controller is the port's own layout
 * (host/sdl/controls.c), told in RetroPad's names:
 *
 *   accelerate   B (the lower button) or R2        brake      A (the right one) or L2
 *   steering     the d-pad or the left stick       gears      R and L
 *   START, SELECT   the keys the program says (ENTER and ESC; PAUSE in a race)
 *   X, Y (in a race)   C and M: the view, the map
 *   in the menus    the d-pad and the stick are the arrows, B is ENTER, A is ESC
 *
 * What the SDL host has beside that is its own and not here: the game's CONTROLS.CFG and the
 * launcher's CONTROLS page, Rally's DOS joystick bindings, the second player's keys, rumble.
 */

#include <string.h>

#include "core.h"
#include "engine/content_profile.h"
#include "host/controls.h"
#include "host/port.h"

void core_pads(void)
{
    core *c = core_get();
    static const struct { int pad; unsigned id; } buttons[] = {
        { PAD_ACCEL, RETRO_DEVICE_ID_JOYPAD_B }, { PAD_BRAKE, RETRO_DEVICE_ID_JOYPAD_A },
        { PAD_LEFT, RETRO_DEVICE_ID_JOYPAD_LEFT }, { PAD_RIGHT, RETRO_DEVICE_ID_JOYPAD_RIGHT },
        { PAD_UP, RETRO_DEVICE_ID_JOYPAD_UP }, { PAD_DOWN, RETRO_DEVICE_ID_JOYPAD_DOWN },
        { PAD_GEAR_UP, RETRO_DEVICE_ID_JOYPAD_R }, { PAD_GEAR_DOWN, RETRO_DEVICE_ID_JOYPAD_L },
        { PAD_START, RETRO_DEVICE_ID_JOYPAD_START }, { PAD_BACK, RETRO_DEVICE_ID_JOYPAD_SELECT },
        { PAD_VIEW, RETRO_DEVICE_ID_JOYPAD_X }, { PAD_MAP, RETRO_DEVICE_ID_JOYPAD_Y },
    };
    for (unsigned p = 0; p < CORE_PADS; p++) {
        for (unsigned i = 0; i < sizeof buttons / sizeof *buttons; i++) {
            c->pad[p][buttons[i].pad] = c->input(p, RETRO_DEVICE_JOYPAD, 0, buttons[i].id) != 0;
            if (c->pad[p][buttons[i].pad]) c->pad_seen[p] = 1;
        }
        c->pad[p][PAD_OK] = c->pad[p][PAD_ACCEL]; c->pad[p][PAD_NO] = c->pad[p][PAD_BRAKE];
        c->stick[p] = c->input(p, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X);
        c->gas[p] = c->input(p, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_BUTTON, RETRO_DEVICE_ID_JOYPAD_R2);
        c->stop[p] = c->input(p, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_BUTTON, RETRO_DEVICE_ID_JOYPAD_L2);
        if (c->stick[p] > 8000 || c->stick[p] < -8000 || c->gas[p] > 8000 || c->stop[p] > 8000) c->pad_seen[p] = 1;
    }
    /* the first controller's buttons as keys: down as what they are now, up as what they went down as */
    for (int b = 0; b < PAD_BUTTONS; b++) {
        const int down = c->pad[0][b];
        if (down == c->pad_was[b]) continue;
        c->pad_was[b] = (unsigned char)down;
        int key = c->pad_key[b];
        if (down) {
            key = b == PAD_START ? c->start_key : b == PAD_BACK ? c->back_key
                : !c->menu ? (b == PAD_VIEW ? 'c' : b == PAD_MAP ? 'm' : 0)
                : b == PAD_OK ? OS_KEY_RETURN : b == PAD_NO ? OS_KEY_ESCAPE
                : b == PAD_UP ? OS_KEY_UP : b == PAD_DOWN ? OS_KEY_DOWN
                : b == PAD_LEFT ? OS_KEY_LEFT : b == PAD_RIGHT ? OS_KEY_RIGHT : 0;
            c->pad_key[b] = key;
        } else c->pad_key[b] = 0;
        if (key) core_key(down, key, 0);
    }
    /* the stick pushed over counts as an arrow held, in the menus */
    const int at[2] = { c->stick[0], c->input(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_Y) };
    for (int ax = 0; ax < 2; ax++) {
        const int now = at[ax] > 16000 ? 1 : at[ax] < -16000 ? -1 : 0;
        if (now == c->stick_was[ax]) continue;
        c->stick_was[ax] = now;
        const int key = !c->menu || !now ? 0 : ax == 0 ? (now > 0 ? OS_KEY_RIGHT : OS_KEY_LEFT) : (now > 0 ? OS_KEY_DOWN : OS_KEY_UP);
        if (c->stick_key[ax]) core_key(0, c->stick_key[ax], 0);
        c->stick_key[ax] = key;
        if (key) core_key(1, key, 0);
    }
}

void controls_init(const char *const key[6])
{
    core *c = core_get();
    (void)key;
    if (!c->start_key) { c->start_key = OS_KEY_RETURN; c->back_key = OS_KEY_ESCAPE; c->menu = 1; }
    c->players = 1;
}

void controls_menu_mode(int on) { core_get()->menu = on; }
void controls_start_back(int start, int back) { core *c = core_get(); c->start_key = start; c->back_key = back; }
void controls_players(int n) { core_get()->players = n < 1 ? 1 : n > OS_PLAYERS ? OS_PLAYERS : n; }
void controls_rumble(float low, float high) { (void)low; (void)high; }

static void sample(int player, player_sample *now)
{
    core *c = core_get();
    static const int keys[6][2] = { { OS_KEY_UP, 0 }, { OS_KEY_DOWN, 0 }, { OS_KEY_LEFT, 0 }, { OS_KEY_RIGHT, 0 },
                                    { OS_KEY_LALT, OS_KEY_RALT }, { OS_KEY_LCTRL, OS_KEY_RCTRL } };
    *now = (player_sample){ 0 };
    if (player < 0 || player >= CORE_PADS) return;
    if (player == 0) {
        for (int i = 0; i < 6; i++) now->held[i] = c->held[keys[i][0]] || (keys[i][1] && c->held[keys[i][1]]);
        if (os_game() != OS_GAME_RALLY) { now->held[4] |= c->held['a']; now->held[5] |= c->held['z']; }
    }
    static const int pad[6] = { PAD_ACCEL, PAD_BRAKE, PAD_LEFT, PAD_RIGHT, PAD_GEAR_UP, PAD_GEAR_DOWN };
    for (int i = 0; i < 6; i++) now->held[i] |= c->pad[player][pad[i]];
    now->stick = player_axis(c->stick[player]);
    now->gas = player_axis(c->gas[player]);
    now->stop = player_axis(c->stop[player]);
}

void controls_read(int player, player_input *me, controls_state *out)
{
    player_sample now;
    sample(player, &now);
    player_step(me, &now, out);
}

int controls_pad(int player, int sw[6])
{
    core *c = core_get();
    static const int pad[6] = { PAD_ACCEL, PAD_BRAKE, PAD_LEFT, PAD_RIGHT, PAD_GEAR_UP, PAD_GEAR_DOWN };
    if (player < 0 || player >= CORE_PADS || !c->pad_seen[player]) return 0;
    for (int k = 0; k < 6; k++) sw[k] = c->pad[player][pad[k]];
    sw[2] |= c->stick[player] < -16000; sw[3] |= c->stick[player] > 16000;
    sw[0] |= player_axis(c->gas[player]) > 0x1ff; sw[1] |= player_axis(c->stop[player]) > 0x1ff;
    return 1;
}

void controls_held(int player, int sw[6])
{
    player_sample now;
    int pad[6];
    sample(player, &now);
    for (int k = 0; k < 6; k++) sw[k] = now.held[k];
    if (controls_pad(player, pad)) for (int k = 0; k < 6; k++) sw[k] |= pad[k];
}

const char *controls_key_name(int i)
{
    static const char *const name[6] = { "Up", "Down", "Left", "Right", "Left Alt", "Left Ctrl" };
    return i >= 0 && i < 6 ? name[i] : "";
}

/* ---- Rally's own menu keys, the launcher's CONTROLS page: not at stage C0 ---- */

void controls_rally_menu_bindings(int on) { (void)on; }
int  controls_rally_menu_key(player_input *me, int event, int allow_accelerator) { (void)me; (void)allow_accelerator; return event; }
void controls_rally_consume(int key) { (void)key; }
int  controls_original_key(int game, int player, int control, int place[2]) { (void)game; (void)player; (void)control; place[0] = place[1] = 0; return 0; }
int  controls_original_pad(int control, int input) { (void)control; (void)input; return 0; }
void controls_key_label(int place, char label[8]) { (void)place; label[0] = 0; }
int  controls_devices(control_device *d) { (void)d; return 0; }
void controls_capture(int on) { (void)on; }
int  controls_captured(void) { return 0; }
