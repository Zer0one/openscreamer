/*
 * controls.c - SDL's game controllers for the rules of host/controls.c (host/input.h).  The
 * keyboard's part of it is in keys.c.
 */
#include <stdio.h>
#include <string.h>
#include "host/controls.h"
#include "host/input.h"
#include "host/settings.h"
#include "host/sdl/keys.h"

/* OS_PAD_ has SDL's buttons in SDL's order, OS_AXIS_ its axes */
_Static_assert(OS_PAD_A == SDL_CONTROLLER_BUTTON_A + 1 && OS_PAD_R3 == SDL_CONTROLLER_BUTTON_RIGHTSTICK + 1 &&
               OS_PAD_RIGHT == SDL_CONTROLLER_BUTTON_DPAD_RIGHT + 1, "the buttons' order");
_Static_assert(OS_AXIS_LX == SDL_CONTROLLER_AXIS_LEFTX && OS_AXIS_RY == SDL_CONTROLLER_AXIS_RIGHTY &&
               OS_AXIS_RT == SDL_CONTROLLER_AXIS_TRIGGERRIGHT, "the axes' order");

/* a controller's number is SDL's instance and 1 */
static SDL_GameController *opened(int pad) { return SDL_GameControllerFromInstanceID(pad - 1); }

static int index_of(int pad)
{
    for (int i = 0; i < SDL_NumJoysticks(); i++) if ((int)SDL_JoystickGetDeviceInstanceID(i) + 1 == pad) return i;
    return -1;
}

/* A run nobody plays -- SDL's dummy video driver -- has no controllers: the player's own is neither
   opened nor made to rumble by it.  OS_NOPADS says it otherwise: 1 for a check that needs a window,
   0 for one that brings controllers of its own. */
static int nobody_plays(void)
{
    const char *said = SDL_getenv("OS_NOPADS"), *video = SDL_GetCurrentVideoDriver();
    if (said) return *said != '0';
    if (!video) video = SDL_getenv("SDL_VIDEODRIVER");
    return video && !strcmp(video, "dummy");
}

int host_pads(int pad[CHOICE_DEVICES])
{
    int n = 0;
    if (nobody_plays()) return 0;
    if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER) && SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) return 0;
    for (int i = 0; i < SDL_NumJoysticks() && n < CHOICE_DEVICES; i++)
        if (SDL_IsGameController(i)) pad[n++] = (int)SDL_JoystickGetDeviceInstanceID(i) + 1;
    return n;
}

void host_pad_is(int pad, control_device *what)
{
    const int i = index_of(pad);
    memset(what, 0, sizeof *what);
    if (i < 0) return;
    const char *name = SDL_GameControllerNameForIndex(i), *serial = NULL;
    SDL_GameController *open = SDL_GameControllerOpen(i);
    SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i), what->kind, sizeof what->kind);
#if SDL_VERSION_ATLEAST(2, 0, 14)
    if (open) serial = SDL_GameControllerGetSerial(open);
#endif
    /* (one word: it is one in the file) */
    for (int k = 0; serial && serial[k] && k < (int)sizeof what->serial - 1; k++) what->serial[k] = serial[k] > ' ' ? serial[k] : '_';
    snprintf(what->name, sizeof what->name, "%s", name ? name : "CONTROLLER");
    if (open) SDL_GameControllerClose(open);
}

int host_pad_open(int pad)
{
    const int i = index_of(pad);
    return i >= 0 && SDL_GameControllerOpen(i) != NULL;
}

void host_pad_close(int pad)            { SDL_GameControllerClose(opened(pad)); }
void host_pads_update(void)             { SDL_GameControllerUpdate(); }
int  host_pad_button(int pad, int input) { return SDL_GameControllerGetButton(opened(pad), (SDL_GameControllerButton)(input - 1)); }
int  host_pad_axis(int pad, int axis)   { return SDL_GameControllerGetAxis(opened(pad), (SDL_GameControllerAxis)axis); }

/* a controller is only told when its strength has changed, or to keep it going */
void host_pad_rumble(int pad, int heavy, int light)
{
    static struct { int pad, heavy, light; Uint32 told; } was[OS_PLAYERS];
    const Uint32 now = SDL_GetTicks();
    int i = 0;
    if (!pad) return;
    if (!gamepad_rumble()) heavy = light = 0;    /* (the launcher's RUMBLE; the games know nothing of it) */
    while (i < OS_PLAYERS && was[i].pad != pad) i++;
    if (i == OS_PLAYERS) {                       /* (a new one takes the place of the one told longest ago) */
        i = 0;
        for (int k = 1; k < OS_PLAYERS; k++) if (now - was[k].told > now - was[i].told) i = k;
        was[i].heavy = was[i].light = -1;
    }
    if (heavy == was[i].heavy && light == was[i].light && (!(heavy | light) || now - was[i].told < 300)) return;
    SDL_GameControllerRumble(opened(pad), (Uint16)heavy, (Uint16)light, 1000);
    was[i].pad = pad; was[i].heavy = heavy; was[i].light = light; was[i].told = now;
}

unsigned host_event_time(void) { return SDL_GetTicks(); }

/* ---- the events: a button's and the stick's come as keys ---- */

static int as_key(SDL_Event *ev, int key, int down)
{
    const SDL_Keycode sym = sdl_key_of(key);
    const Uint32 stamp = ev->common.timestamp;
    memset(ev, 0, sizeof *ev);
    ev->type = down ? SDL_KEYDOWN : SDL_KEYUP;
    ev->key.timestamp = stamp;
    ev->key.state = down ? SDL_PRESSED : SDL_RELEASED;
    ev->key.keysym.sym = sym;
    ev->key.keysym.scancode = SDL_GetScancodeFromKey(sym);
    return 1;
}

static int poll_controls(SDL_Event *ev)
{
    static int pending;
    controls_pads_look();
    if (pending) {                               /* (the stick straight across: the new arrow after the old one's release) */
        const int key = pending;
        pending = 0;
        return as_key(ev, key, 1);
    }
    while (SDL_PollEvent(ev)) {
        int up, down, key;
        switch (ev->type) {
        case SDL_CONTROLLERDEVICEADDED:
            controls_pad_added((int)SDL_JoystickGetDeviceInstanceID(ev->cdevice.which) + 1);
            continue;
        case SDL_CONTROLLERDEVICEREMOVED:
            controls_pad_removed(ev->cdevice.which + 1);
            continue;
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP:
            down = ev->type == SDL_CONTROLLERBUTTONDOWN;
            key = controls_pad_button(ev->cbutton.which + 1, ev->cbutton.button + 1, down);
            if (key) return as_key(ev, key, down);
            continue;
        case SDL_CONTROLLERAXISMOTION:
            controls_pad_axis(ev->caxis.which + 1, ev->caxis.axis, ev->caxis.value, &up, &down);
            if (up) { pending = down; return as_key(ev, up, 0); }
            if (down) return as_key(ev, down, 1);
            continue;
        default: return 1;
        }
    }
    return 0;
}

int controls_poll(SDL_Event *ev)
{
    const int got = poll_controls(ev);
    if (got && ev->type == SDL_KEYDOWN) controls_key_made(os_key_of(ev->key.keysym.sym), ev->key.timestamp);
    return got;
}
