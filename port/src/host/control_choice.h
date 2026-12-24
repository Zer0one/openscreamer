/*
 * control_choice.h - the controls chosen on the launcher's CONTROLS page, and their file.
 *
 * One table for the three games: for each of two players the six driving controls (accelerate,
 * brake, left, right, gear up, gear down), each with a key and with an input of the game
 * controller, and which controller is whose.  A control nobody has touched is THE ORIGINAL'S:
 * whatever the game that is played has for it in its own CONTROLS.CFG -- the three do not agree
 * on every key (gear up is Alt in Screamer, the right Shift in the other two), so the table says
 * "the original's" and not a key.
 *
 * No SDL here: a key is its place (engine/keys.h), a controller's input one of OS_PAD_.
 */
#ifndef OPENSCREAMER_CONTROL_CHOICE_H
#define OPENSCREAMER_CONTROL_CHOICE_H

#include <stddef.h>
#include "engine/player_input.h"

enum { OS_CONTROLS = 6 };                       /* accelerate, brake, left, right, gear up, gear down */

/* what a game controller has, by the names an Xbox one has them */
enum {
    OS_PAD_NONE = 0,
    OS_PAD_A, OS_PAD_B, OS_PAD_X, OS_PAD_Y, OS_PAD_BACK, OS_PAD_GUIDE, OS_PAD_START, OS_PAD_L3, OS_PAD_R3,
    OS_PAD_LB, OS_PAD_RB, OS_PAD_UP, OS_PAD_DOWN, OS_PAD_LEFT, OS_PAD_RIGHT,
    OS_PAD_LT, OS_PAD_RT,
    OS_PAD_LS_LEFT, OS_PAD_LS_RIGHT, OS_PAD_LS_UP, OS_PAD_LS_DOWN,
    OS_PAD_RS_LEFT, OS_PAD_RS_RIGHT, OS_PAD_RS_UP, OS_PAD_RS_DOWN,
    OS_PAD_INPUTS
};

/* what a control is set to: > 0 a key's place or an OS_PAD_ input; < 0 the original's of a
   player's control (its own, or the one it has changed places with) */
#define CHOICE_ORIGINAL(player, control) (-1 - ((player) * OS_CONTROLS + (control)))
#define CHOICE_PLAYER_OF(value)  ((-1 - (value)) / OS_CONTROLS)
#define CHOICE_CONTROL_OF(value) ((-1 - (value)) % OS_CONTROLS)

/* a controller as it is known again: what it is (SDL's GUID), its own number when it has one */
typedef struct { char kind[40], serial[40], name[64]; } control_device;
enum { CHOICE_PAD_AUTOMATIC, CHOICE_PAD_GIVEN, CHOICE_PAD_NONE };
#define CHOICE_DEVICES 8                        /* controllers looked at, at most */

typedef struct {
    int key[OS_PLAYERS][OS_CONTROLS], pad[OS_PLAYERS][OS_CONTROLS];
    int which[OS_PLAYERS];                      /* CHOICE_PAD_ */
    control_device device[OS_PLAYERS];          /* of a given one */
} control_choice;

void choice_reset(control_choice *c);           /* everything the originals', the controllers automatic */
int  choice_touched(const control_choice *c, int player);      /* has anything been chosen for him */

/* Sets a control to a key (or an input: pads).  When another control has it, the two change
   places; the answer is that control, player * OS_CONTROLS + control, or -1.  A key is in use for
   either player, an input only for the controller's own.  `has` says whether the original's
   (player, control) is made with it: 0 no, 1 in some of the games, 2 in all. */
typedef int (*choice_has)(int player, int control, int code);
int choice_set(control_choice *c, int pads, int player, int control, int code, choice_has has);

/* The keys and inputs that are the games' own in a race and keep their place: views, mirror,
   radar, pause, the way out. */
int choice_key_reserved(int place);
int choice_pad_reserved(int input);

/* a name for the page and the file, 7 letters at most; NULL: none (such a key is not taken) */
const char *choice_key_name(int place);
const char *choice_pad_name(int input);

/* Which of the `n` controllers there are is whose: whose[p] is an index or -1.  `had` is who has
   which now (-1 none): the automatic ones keep theirs.  Only the first `players` are given one. */
void choice_share(const control_choice *c, const control_device *there, int n, int players,
                  const int had[OS_PLAYERS], int whose[OS_PLAYERS]);

/* the file: text, only what has been chosen; no file, nothing chosen.  0: it could not be written */
void choice_load(control_choice *c, const char *path);
int  choice_save(const control_choice *c, const char *path);

#endif
