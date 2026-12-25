/*
 * input.h - a host's keys and game controllers, as host/controls.c asks for them and as it is told
 * what happened to them.
 *
 * THE RULES ARE IN controls.c, ONCE FOR EVERY HOST: which key and which button is which control,
 * what a button is in a menu, who has which controller.  A host only says what is held: a key by
 * its place (host_key_held in host.h), a controller's buttons and axes by the names an Xbox one
 * has them (OS_PAD_, host/control_choice.h).
 *
 * A controller is a number from 1 up that it keeps for as long as it is connected; 0 is none.
 */
#ifndef OPENSCREAMER_HOST_INPUT_H
#define OPENSCREAMER_HOST_INPUT_H

#include "host/control_choice.h"

/* a controller's axes: left and up are negative, a trigger is 0 when it is let go */
enum { OS_AXIS_LX, OS_AXIS_LY, OS_AXIS_RX, OS_AXIS_RY, OS_AXIS_LT, OS_AXIS_RT, OS_AXES };

/* ---- what a host answers ---- */

/* A key's place by the name openscreamer.cfg has for it (SDL's: "Up", "Left Alt", "A"), 0: no
   such key; and the name of a place, "" for none.  A key the engines have no number for gets one
   of the host's own, from OS_KEY_HOST up. */
enum { OS_KEY_HOST = 1024 };
int         host_key_named(const char *name);
const char *host_key_name(int place);
int         host_key_print(int place);                     /* the character printed there on this keyboard, 0: none */

int  host_pads(int pad[CHOICE_DEVICES]);                   /* the controllers there are, in the order they were connected */
void host_pad_is(int pad, control_device *what);           /* what it is, to know it again */
int  host_pad_open(int pad);                               /* a player has it (0: it cannot be had); each open wants its close */
void host_pad_close(int pad);
void host_pads_update(void);                               /* their state as it is now */
int  host_pad_button(int pad, int input);                  /* a button (OS_PAD_A .. OS_PAD_RIGHT) of an open one is down */
int  host_pad_axis(int pad, int axis);                     /* -32768 .. 32767 */
void host_pad_rumble(int pad, int heavy, int light);       /* 0 .. 65535 each, every picture; pad 0: there is none */

unsigned host_event_time(void);                            /* now, on the clock controls_key_made is told by */

/* ---- what a host tells (controls.c): the events of its controllers, in their order ---- */

void controls_pads_look(void);                             /* before a look for events: a missing controller may be there */
void controls_pad_added(int pad);
void controls_pad_removed(int pad);
/* a button of any controller: the key (engine/keys.h) that goes down or comes up with it, 0: none */
int  controls_pad_button(int pad, int input, int down);
/* an axis has moved: the key that comes up and then the one that goes down, 0: none */
void controls_pad_axis(int pad, int axis, int value, int *up, int *down);
/* a key of the keyboard, or one made of a button, went down at that time (host_event_time) */
void controls_key_made(int key, unsigned at);

#endif
