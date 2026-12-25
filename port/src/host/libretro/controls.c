/*
 * controls.c - a Libretro frontend's keyboard and RetroPads for the rules of host/controls.c
 * (host/input.h).  The rules, the layout and the files are the program's, the same as with a
 * window; here is only what is held.
 *
 * RetroPad names its buttons as Nintendo's are, OS_PAD_ as an Xbox controller's: the lower button
 * is B here and A there, by its place.
 *
 * A frontend does not say whether anybody holds a controller.  One counts as connected from the
 * first time something is pressed on it, with those of the ports before it: port 1's player is
 * always the first.
 *
 * THE KEYBOARD TWICE.  A frontend that has not given the keyboard to the core (RetroArch without
 * Game Focus) sends a key twice: as the key, and as the RetroPad button it is bound to -- the
 * arrows are the D-pad, Enter is Start.  Where the button would make the very key that is held,
 * it makes none: a menu moves one line, not two.  A key bound to a button that means something
 * else (Z is the lower button) cannot be told from the button: that is what Game Focus is for.
 *
 * THE MOTORS.  The game says how each controller shakes (host_pad_rumble); the frontend is told at
 * the end of every picture, what the game wants or nothing while the Gamepad Rumble option is off.
 * Turned on again, the option finds what the game wants now.
 */

#include <stdio.h>
#include <string.h>

#include "core.h"
#include "engine/content_profile.h"
#include "host/controls.h"
#include "host/host.h"
#include "host/input.h"

/* a controller's number is its port and 1 */

int host_pads(int pad[CHOICE_DEVICES])
{
    const int n = core_get()->pads;
    for (int i = 0; i < n; i++) pad[i] = i + 1;
    return n;
}

void host_pad_is(int pad, control_device *what)
{
    memset(what, 0, sizeof *what);
    snprintf(what->kind, sizeof what->kind, "retropad");
    snprintf(what->serial, sizeof what->serial, "%d", pad);
    snprintf(what->name, sizeof what->name, "RETROPAD %d", pad);
}

int      host_pad_open(int pad)              { return pad >= 1 && pad <= core_get()->pads; }
void     host_pad_close(int pad)             { (void)pad; }
void     host_pads_update(void)              { }
int      host_pad_button(int pad, int input) { return core_get()->button[pad - 1][input]; }
int      host_pad_axis(int pad, int axis)    { return core_get()->axis[pad - 1][axis]; }
unsigned host_event_time(void)               { return (unsigned)core_get()->runs; }

/* what the game wants of a controller's two motors.  A frontend keeps a motor going until it is
   told otherwise: core_rumble stops it when the game has said nothing for a second, as SDL does */
void host_pad_rumble(int pad, int heavy, int light)
{
    core *c = core_get();
    if (pad < 1 || pad > CORE_PADS) return;
    c->shaken = c->runs;
    c->shake[pad - 1][0] = heavy; c->shake[pad - 1][1] = light;
}

static void motors(core *c, unsigned p, int heavy, int light)
{
    if (!c->rumble || (heavy == c->motor[p][0] && light == c->motor[p][1])) return;
    c->rumble(p, RETRO_RUMBLE_STRONG, (uint16_t)heavy);
    c->rumble(p, RETRO_RUMBLE_WEAK, (uint16_t)light);
    c->motor[p][0] = heavy; c->motor[p][1] = light;
}

void core_rumble(void)
{
    core *c = core_get();
    if (c->runs - c->shaken > 60) memset(c->shake, 0, sizeof c->shake);
    for (unsigned p = 0; p < CORE_PADS; p++)
        motors(c, p, c->chosen.rumble ? c->shake[p][0] : 0, c->chosen.rumble ? c->shake[p][1] : 0);
}

void core_rumble_off(void)
{
    core *c = core_get();
    memset(c->shake, 0, sizeof c->shake);
    for (unsigned p = 0; p < CORE_PADS; p++) motors(c, p, 0, 0);
}

/* WHAT EACH BUTTON DOES, for the frontend's Controls page: the program's own layout (host/controls.c),
   the same for both players.  The west button is the radar's zoom in Screamer and the mirror in the
   other two. */
#define PAD_TOLD(port, west) \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT,   "Steer Left" }, \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT,  "Steer Right" }, \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP,     "Menu Up" }, \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN,   "Menu Down" }, \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B,      "Accelerate / Menu Choose" }, \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A,      "Brake / Menu Back" }, \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_Y,      west }, \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_X,      "Change View" }, \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L,      "Gear Down" }, \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R,      "Gear Up" }, \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L2,     "Brake (Analog)" }, \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R2,     "Accelerate (Analog)" }, \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START,  "Menu Choose (Enter)" }, \
    { port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_SELECT, "Pause / Menu Back (Esc)" }, \
    { port, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X, "Steer (Analog)" }, \
    { port, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_Y, "Menu Up / Down" }

void core_pads_tell(core *c)
{
    static const struct retro_input_descriptor radar[] = { PAD_TOLD(0, "Radar Zoom"), PAD_TOLD(1, "Radar Zoom"), { 0, 0, 0, 0, NULL } };
    static const struct retro_input_descriptor mirror[] = { PAD_TOLD(0, "Mirror"), PAD_TOLD(1, "Mirror"), { 0, 0, 0, 0, NULL } };
    c->env(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS, (void *)(c->game == OS_GAME_SCREAMER ? radar : mirror));
}

/* the controllers as they are now, and what has changed on them since the last picture */
void core_pads(void)
{
    static const unsigned char id[OS_PAD_LT] = {
        [OS_PAD_A] = RETRO_DEVICE_ID_JOYPAD_B, [OS_PAD_B] = RETRO_DEVICE_ID_JOYPAD_A,
        [OS_PAD_X] = RETRO_DEVICE_ID_JOYPAD_Y, [OS_PAD_Y] = RETRO_DEVICE_ID_JOYPAD_X,
        [OS_PAD_BACK] = RETRO_DEVICE_ID_JOYPAD_SELECT, [OS_PAD_START] = RETRO_DEVICE_ID_JOYPAD_START,
        [OS_PAD_L3] = RETRO_DEVICE_ID_JOYPAD_L3, [OS_PAD_R3] = RETRO_DEVICE_ID_JOYPAD_R3,
        [OS_PAD_LB] = RETRO_DEVICE_ID_JOYPAD_L, [OS_PAD_RB] = RETRO_DEVICE_ID_JOYPAD_R,
        [OS_PAD_UP] = RETRO_DEVICE_ID_JOYPAD_UP, [OS_PAD_DOWN] = RETRO_DEVICE_ID_JOYPAD_DOWN,
        [OS_PAD_LEFT] = RETRO_DEVICE_ID_JOYPAD_LEFT, [OS_PAD_RIGHT] = RETRO_DEVICE_ID_JOYPAD_RIGHT,
    };
    static const struct { unsigned index, id; } stick[OS_AXIS_LT] = {
        [OS_AXIS_LX] = { RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X }, [OS_AXIS_LY] = { RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_Y },
        [OS_AXIS_RX] = { RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_X }, [OS_AXIS_RY] = { RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_Y },
    };
    core *c = core_get();
    unsigned char button[CORE_PADS][OS_PAD_LT] = { { 0 } };
    int axis[CORE_PADS][OS_AXES];
    const int had = c->pads;

    for (unsigned p = 0; p < CORE_PADS; p++) {
        int used = 0;
        for (int b = OS_PAD_A; b < OS_PAD_LT; b++)
            if (b != OS_PAD_GUIDE) used |= button[p][b] = c->input(p, RETRO_DEVICE_JOYPAD, 0, id[b]) != 0;
        for (int a = 0; a < OS_AXIS_LT; a++) axis[p][a] = c->input(p, RETRO_DEVICE_ANALOG, stick[a].index, stick[a].id);
        for (int t = 0; t < 2; t++) {            /* (a trigger that is a plain button is all the way or not at all) */
            const unsigned which = t ? RETRO_DEVICE_ID_JOYPAD_R2 : RETRO_DEVICE_ID_JOYPAD_L2;
            const int v = c->input(p, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_BUTTON, which);
            axis[p][OS_AXIS_LT + t] = v > 0 ? v : c->input(p, RETRO_DEVICE_JOYPAD, 0, which) ? 32767 : 0;
        }
        for (int a = 0; a < OS_AXES; a++) used |= axis[p][a] > 8000 || axis[p][a] < -8000;
        if (used && c->pads <= (int)p) c->pads = (int)p + 1;
    }
    for (int p = had; p < c->pads; p++) controls_pad_added(p + 1);
    controls_pads_look();
    /* all of them as they are, and then each change: a key made of one finds the others in place */
    unsigned char was[CORE_PADS][OS_PAD_LT];
    int stood[CORE_PADS][OS_AXES];
    memcpy(was, c->button, sizeof was); memcpy(c->button, button, sizeof button);
    memcpy(stood, c->axis, sizeof stood); memcpy(c->axis, axis, sizeof axis);
    for (int p = 0; p < c->pads; p++) {
        for (int b = OS_PAD_A; b < OS_PAD_LT; b++) {
            if (button[p][b] == was[p][b]) continue;
            const int key = controls_pad_button(p + 1, b, button[p][b]);
            if (!key) continue;
            /* the keyboard holds this very key: it is the key bound to the button (see the top) */
            if (button[p][b] && key < CORE_KEYS && c->held[key]) { c->quiet[p][b] = 1; continue; }
            if (!button[p][b] && c->quiet[p][b]) { c->quiet[p][b] = 0; continue; }
            core_made_key(button[p][b], key);
        }
        for (int a = 0; a < OS_AXES; a++) {
            int up, down;
            if (axis[p][a] == stood[p][a]) continue;
            controls_pad_axis(p + 1, a, axis[p][a], &up, &down);
            if (up) core_made_key(0, up);
            if (down) core_made_key(1, down);
        }
    }
}

/* ---- the keys' names, as openscreamer.cfg has them (SDL's) ---- */

static const struct { const char *name; int place; } g_names[] = {
    { "Up", OS_KEY_UP }, { "Down", OS_KEY_DOWN }, { "Left", OS_KEY_LEFT }, { "Right", OS_KEY_RIGHT },
    { "Left Ctrl", OS_KEY_LCTRL }, { "Right Ctrl", OS_KEY_RCTRL }, { "Left Shift", OS_KEY_LSHIFT }, { "Right Shift", OS_KEY_RSHIFT },
    { "Left Alt", OS_KEY_LALT }, { "Right Alt", OS_KEY_RALT }, { "Return", OS_KEY_RETURN }, { "Escape", OS_KEY_ESCAPE },
    { "Backspace", OS_KEY_BACKSPACE }, { "Tab", OS_KEY_TAB }, { "Space", OS_KEY_SPACE }, { "CapsLock", OS_KEY_CAPSLOCK },
    { "Pause", OS_KEY_PAUSE }, { "Insert", OS_KEY_INSERT }, { "Delete", OS_KEY_DELETE }, { "Home", OS_KEY_HOME }, { "End", OS_KEY_END },
    { "PageUp", OS_KEY_PAGEUP }, { "PageDown", OS_KEY_PAGEDOWN }, { "Keypad Enter", OS_KEY_KP_ENTER }, { "Keypad .", OS_KEY_KP_PERIOD },
    { "Keypad /", OS_KEY_KP_DIVIDE }, { "Keypad *", OS_KEY_KP_MULTIPLY }, { "Keypad -", OS_KEY_KP_MINUS }, { "Keypad +", OS_KEY_KP_PLUS },
    { "Keypad =", OS_KEY_KP_EQUALS },
};

const char *host_key_name(int place)
{
    static char name[12];
    for (size_t i = 0; i < sizeof g_names / sizeof *g_names; i++) if (g_names[i].place == place) return g_names[i].name;
    if (place > 32 && place < 127) snprintf(name, sizeof name, "%c", place >= 'a' && place <= 'z' ? place - 'a' + 'A' : place);
    else if (place >= OS_KEY_F1 && place <= OS_KEY_F12) snprintf(name, sizeof name, "F%d", place - OS_KEY_F1 + 1);
    else if (place >= OS_KEY_KP_0 && place <= OS_KEY_KP_9) snprintf(name, sizeof name, "Keypad %d", place - OS_KEY_KP_0);
    else return "";
    return name;
}

static int same_name(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) if ((*a >= 'A' && *a <= 'Z' ? *a + 32 : *a) != (*b >= 'A' && *b <= 'Z' ? *b + 32 : *b)) return 0;
    return *a == *b;
}

int host_key_named(const char *name)
{
    for (int place = 1; place < CORE_KEYS; place++) {
        const char *is = host_key_name(place);
        if (*is && same_name(is, name)) return place;
    }
    return OS_KEY_NONE;
}

int host_key_print(int place) { return place > 32 && place < 127 ? place : 0; }
