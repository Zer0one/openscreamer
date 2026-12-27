/*
 * keys.h - the keys, and what else happens at a window, as the engines know them.  No SDL: a
 * host turns its own codes into these (host/sdl/keys.c), and they are never written to a file.
 *
 * A key that prints is its character, small letters for the letters; the others are numbered
 * past the characters.  The numbers are the ones Libretro gives its keys (RETROK_*), so that a
 * core has nothing to translate.
 */
#ifndef OPENSCREAMER_KEYS_H
#define OPENSCREAMER_KEYS_H

enum {
    OS_KEY_NONE = 0,
    OS_KEY_BACKSPACE = 8, OS_KEY_TAB = 9, OS_KEY_RETURN = 13, OS_KEY_PAUSE = 19, OS_KEY_ESCAPE = 27,
    OS_KEY_SPACE = 32, OS_KEY_DELETE = 127,
    OS_KEY_KP_0 = 256, OS_KEY_KP_1, OS_KEY_KP_2, OS_KEY_KP_3, OS_KEY_KP_4, OS_KEY_KP_5, OS_KEY_KP_6, OS_KEY_KP_7,
    OS_KEY_KP_8, OS_KEY_KP_9, OS_KEY_KP_PERIOD, OS_KEY_KP_DIVIDE, OS_KEY_KP_MULTIPLY, OS_KEY_KP_MINUS,
    OS_KEY_KP_PLUS, OS_KEY_KP_ENTER, OS_KEY_KP_EQUALS,
    OS_KEY_UP = 273, OS_KEY_DOWN, OS_KEY_RIGHT, OS_KEY_LEFT, OS_KEY_INSERT, OS_KEY_HOME, OS_KEY_END,
    OS_KEY_PAGEUP, OS_KEY_PAGEDOWN,
    OS_KEY_F1 = 282, OS_KEY_F2, OS_KEY_F3, OS_KEY_F4, OS_KEY_F5, OS_KEY_F6, OS_KEY_F7, OS_KEY_F8, OS_KEY_F9,
    OS_KEY_F10, OS_KEY_F11, OS_KEY_F12,
    OS_KEY_CAPSLOCK = 301, OS_KEY_RSHIFT = 303, OS_KEY_LSHIFT, OS_KEY_RCTRL, OS_KEY_LCTRL, OS_KEY_RALT, OS_KEY_LALT,
    OS_KEY_VIEW_1 = 509, OS_KEY_VIEW_2,      /* no key's: two players, the view button of each one's controller */
    OS_KEY_OTHER = 511                      /* a key the engines have no name for */
};

/* something that happened, one at a time (host_poll) */
typedef enum {
    OS_EVENT_OTHER,                         /* (nothing the engines know: it is passed over) */
    OS_EVENT_QUIT, OS_EVENT_KEY_DOWN, OS_EVENT_KEY_UP, OS_EVENT_MOUSE_DOWN, OS_EVENT_MOUSE_MOVE, OS_EVENT_FOCUS_LOST
} os_event_type;

typedef struct {
    os_event_type type;
    int key;                                /* the key by what is printed on it, on this keyboard */
    int place;                              /* the key by where it is: what an American keyboard has there; 0: not from a keyboard */
    int repeat;                             /* it is held, and comes again */
    int gui;                                /* with the Command or Windows key */
    int button;                             /* the mouse's: 1 is the left one */
    int x, y;                               /* where it is on the screen (host.h: HOST_SCREEN_W x HOST_SCREEN_H) */
    int dx, dy;                             /* how far it moved */
} os_event;

#endif
