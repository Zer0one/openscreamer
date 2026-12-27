/*
 * keys.c - SDL's keys and events into the engines' own (engine/keys.h) and back.
 *
 * SDL has two numbers for a key: its keycode, what the keyboard's layout prints on it, and its
 * scancode, where it is.  The engines have the same two, `key` and `place` of an event, in one
 * numbering: a place is named by the key an American keyboard has there.
 */

#include "host/host.h"
#include "host/input.h"
#include "host/sdl/keys.h"

static const struct { int key; SDL_Keycode sdl; SDL_Scancode place; } g_keys[] = {
    { OS_KEY_BACKSPACE, SDLK_BACKSPACE, SDL_SCANCODE_BACKSPACE }, { OS_KEY_TAB, SDLK_TAB, SDL_SCANCODE_TAB },
    { OS_KEY_RETURN, SDLK_RETURN, SDL_SCANCODE_RETURN }, { OS_KEY_PAUSE, SDLK_PAUSE, SDL_SCANCODE_PAUSE },
    { OS_KEY_ESCAPE, SDLK_ESCAPE, SDL_SCANCODE_ESCAPE }, { OS_KEY_SPACE, SDLK_SPACE, SDL_SCANCODE_SPACE },
    { OS_KEY_DELETE, SDLK_DELETE, SDL_SCANCODE_DELETE },
    { '-', SDLK_MINUS, SDL_SCANCODE_MINUS }, { '=', SDLK_EQUALS, SDL_SCANCODE_EQUALS },
    { '[', SDLK_LEFTBRACKET, SDL_SCANCODE_LEFTBRACKET }, { ']', SDLK_RIGHTBRACKET, SDL_SCANCODE_RIGHTBRACKET },
    { '\\', SDLK_BACKSLASH, SDL_SCANCODE_BACKSLASH }, { ';', SDLK_SEMICOLON, SDL_SCANCODE_SEMICOLON },
    { '\'', SDLK_QUOTE, SDL_SCANCODE_APOSTROPHE }, { '`', SDLK_BACKQUOTE, SDL_SCANCODE_GRAVE },
    { ',', SDLK_COMMA, SDL_SCANCODE_COMMA }, { '.', SDLK_PERIOD, SDL_SCANCODE_PERIOD }, { '/', SDLK_SLASH, SDL_SCANCODE_SLASH },
    { '0', SDLK_0, SDL_SCANCODE_0 },
    { OS_KEY_KP_0, SDLK_KP_0, SDL_SCANCODE_KP_0 }, { OS_KEY_KP_PERIOD, SDLK_KP_PERIOD, SDL_SCANCODE_KP_PERIOD },
    { OS_KEY_KP_DIVIDE, SDLK_KP_DIVIDE, SDL_SCANCODE_KP_DIVIDE }, { OS_KEY_KP_MULTIPLY, SDLK_KP_MULTIPLY, SDL_SCANCODE_KP_MULTIPLY },
    { OS_KEY_KP_MINUS, SDLK_KP_MINUS, SDL_SCANCODE_KP_MINUS }, { OS_KEY_KP_PLUS, SDLK_KP_PLUS, SDL_SCANCODE_KP_PLUS },
    { OS_KEY_KP_ENTER, SDLK_KP_ENTER, SDL_SCANCODE_KP_ENTER }, { OS_KEY_KP_EQUALS, SDLK_KP_EQUALS, SDL_SCANCODE_KP_EQUALS },
    { OS_KEY_UP, SDLK_UP, SDL_SCANCODE_UP }, { OS_KEY_DOWN, SDLK_DOWN, SDL_SCANCODE_DOWN },
    { OS_KEY_RIGHT, SDLK_RIGHT, SDL_SCANCODE_RIGHT }, { OS_KEY_LEFT, SDLK_LEFT, SDL_SCANCODE_LEFT },
    { OS_KEY_INSERT, SDLK_INSERT, SDL_SCANCODE_INSERT }, { OS_KEY_HOME, SDLK_HOME, SDL_SCANCODE_HOME },
    { OS_KEY_END, SDLK_END, SDL_SCANCODE_END }, { OS_KEY_PAGEUP, SDLK_PAGEUP, SDL_SCANCODE_PAGEUP },
    { OS_KEY_PAGEDOWN, SDLK_PAGEDOWN, SDL_SCANCODE_PAGEDOWN },
    { OS_KEY_CAPSLOCK, SDLK_CAPSLOCK, SDL_SCANCODE_CAPSLOCK },
    { OS_KEY_RSHIFT, SDLK_RSHIFT, SDL_SCANCODE_RSHIFT }, { OS_KEY_LSHIFT, SDLK_LSHIFT, SDL_SCANCODE_LSHIFT },
    { OS_KEY_RCTRL, SDLK_RCTRL, SDL_SCANCODE_RCTRL }, { OS_KEY_LCTRL, SDLK_LCTRL, SDL_SCANCODE_LCTRL },
    { OS_KEY_RALT, SDLK_RALT, SDL_SCANCODE_RALT }, { OS_KEY_LALT, SDLK_LALT, SDL_SCANCODE_LALT },
    /* (places no keyboard has: these two come from a controller) */
    { OS_KEY_VIEW_1, SDL_SCANCODE_TO_KEYCODE(509), (SDL_Scancode)509 }, { OS_KEY_VIEW_2, SDL_SCANCODE_TO_KEYCODE(510), (SDL_Scancode)510 },
};
#define KEYS ((int)(sizeof g_keys / sizeof *g_keys))

/* the runs of keys that follow one another in all three numberings */
static const struct { int key, count; SDL_Keycode sdl; SDL_Scancode place; } g_runs[] = {
    { 'a', 26, SDLK_a, SDL_SCANCODE_A }, { '1', 9, SDLK_1, SDL_SCANCODE_1 },
    { OS_KEY_KP_1, 9, SDLK_KP_1, SDL_SCANCODE_KP_1 }, { OS_KEY_F1, 12, SDLK_F1, SDL_SCANCODE_F1 },
};
#define RUNS ((int)(sizeof g_runs / sizeof *g_runs))

/* a key that prints is its character in SDL too, whatever the layout */
int os_key_of(SDL_Keycode key)
{
    if (key >= 0 && key < 256) return key;
    for (int i = 0; i < KEYS; i++) if (g_keys[i].sdl == key) return g_keys[i].key;
    for (int i = 0; i < RUNS; i++) if (key >= g_runs[i].sdl && key < g_runs[i].sdl + g_runs[i].count) return g_runs[i].key + (key - g_runs[i].sdl);
    return OS_KEY_OTHER;
}

SDL_Keycode sdl_key_of(int key)
{
    if (key >= 0 && key < 256) return key;
    for (int i = 0; i < KEYS; i++) if (g_keys[i].key == key) return g_keys[i].sdl;
    for (int i = 0; i < RUNS; i++) if (key >= g_runs[i].key && key < g_runs[i].key + g_runs[i].count) return g_runs[i].sdl + (key - g_runs[i].key);
    return SDLK_UNKNOWN;
}

int os_place_of(SDL_Scancode place)
{
    if (place == SDL_SCANCODE_UNKNOWN) return OS_KEY_NONE;
    for (int i = 0; i < KEYS; i++) if (g_keys[i].place == place) return g_keys[i].key;
    for (int i = 0; i < RUNS; i++) if (place >= g_runs[i].place && (int)place < (int)g_runs[i].place + g_runs[i].count) return g_runs[i].key + (int)(place - g_runs[i].place);
    return OS_KEY_OTHER;
}

SDL_Scancode sdl_place_of(int place)
{
    for (int i = 0; i < KEYS; i++) if (g_keys[i].key == place) return g_keys[i].place;
    for (int i = 0; i < RUNS; i++) if (place >= g_runs[i].key && place < g_runs[i].key + g_runs[i].count) return (SDL_Scancode)((int)g_runs[i].place + (place - g_runs[i].key));
    return place >= OS_KEY_HOST && place < OS_KEY_HOST + SDL_NUM_SCANCODES ? (SDL_Scancode)(place - OS_KEY_HOST) : SDL_SCANCODE_UNKNOWN;
}

/* ---- the keyboard, for the rules of host/controls.c (host/input.h) ---- */

int host_key_held(int place)
{
    return SDL_GetKeyboardState(NULL)[sdl_place_of(place)] != 0;
}

int host_key_named(const char *name)
{
    const SDL_Scancode at = SDL_GetScancodeFromName(name);
    const int place = os_place_of(at);
    return place == OS_KEY_OTHER ? OS_KEY_HOST + (int)at : place;
}

const char *host_key_name(int place) { return SDL_GetScancodeName(sdl_place_of(place)); }

int host_key_print(int place)
{
    const SDL_Keycode key = SDL_GetKeyFromScancode(sdl_place_of(place));
    return key > 0 && key < 256 ? key : 0;
}

void os_event_of(const SDL_Event *from, os_event *to)
{
    *to = (os_event){ .type = OS_EVENT_OTHER };
    switch (from->type) {
    case SDL_QUIT: to->type = OS_EVENT_QUIT; break;
    case SDL_KEYDOWN: case SDL_KEYUP:
        to->type = from->type == SDL_KEYDOWN ? OS_EVENT_KEY_DOWN : OS_EVENT_KEY_UP;
        to->key = os_key_of(from->key.keysym.sym);
        to->place = os_place_of(from->key.keysym.scancode);
        to->repeat = from->key.repeat;
        to->gui = (from->key.keysym.mod & KMOD_GUI) != 0;
        break;
    case SDL_MOUSEBUTTONDOWN:
        to->type = OS_EVENT_MOUSE_DOWN;
        to->button = from->button.button;
        to->x = from->button.x; to->y = from->button.y;
        break;
    case SDL_MOUSEMOTION:
        to->type = OS_EVENT_MOUSE_MOVE;
        to->x = from->motion.x; to->y = from->motion.y;
        to->dx = from->motion.xrel; to->dy = from->motion.yrel;
        break;
    case SDL_WINDOWEVENT:
        if (from->window.event == SDL_WINDOWEVENT_FOCUS_LOST) to->type = OS_EVENT_FOCUS_LOST;
        break;
    default: break;
    }
}
