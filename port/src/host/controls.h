/*
 * controls.h - what the player's hands are doing: the six controls of a race.  Keys are the
 * engines' (engine/keys.h); host/controls.c answers it, for every host, from the keys and the
 * controllers a host tells it of (host/input.h).
 *
 * The game (0x24d40) fills six words once a frame, each 0..0x3ff -- accelerate,
 * brake, left, right, gear up, gear down (0x1987c..0x19890) -- from six
 * 0x1c-byte records read out of CONFIG\CONTROLS.CFG (0x1b2f4).  A record is a
 * KEY (kind 1: the word is 0x3ff while the key at +0x18 is down) or a JOYSTICK
 * axis or button (kinds 0 and 2), and the driving code treats the two apart:
 * a key's steering and braking are eased in, a stick's are taken as they are.
 */
#ifndef SCREAMER_CONTROLS_H
#define SCREAMER_CONTROLS_H

#include "engine/player_input.h"
#include "host/control_choice.h"

/* key[i]: a key's name for control i (accelerate, brake, left, right, gear up,
   gear down) from the port's settings, or "" / NULL = the game's own file */
void controls_init(const char *const key[6]);
/* player 0..OS_PLAYERS - 1: the keys and the game controller of that player.  What has to be kept
   from one reading to the next is in `me`, the program's */
void controls_read(int player, player_input *me, controls_state *out);
void controls_rally_menu_bindings(int on);          /* 0 off, 1 a page, 2 a race's result page */
int  controls_rally_menu_key(player_input *me, int event, int allow_accelerator);
/* A result page has moved its choice with this arrow: the key, and the ones beside it that
   the original clears with it, are not seen again until their next make. */
void controls_rally_consume(int key);
/* a player's steering sensitivity where one was chosen, in tenths; 0: what the game's file has (settings.h) */
int  controls_rally_steering(int player);
/* 1 = the controller's buttons work the menus (arrows, ENTER, ESC);
   0 = they are the car's (only START, BACK and Y are turned into keys) */
void controls_menu_mode(int on);
/* the keys START and BACK are (0: none) -- ENTER and ESC unless the program says otherwise:
   in a race START is PAUSE (the game's pause screen, and out of it again) */
void controls_start_back(int start, int back);
/* a player's controller's heavy and light motor, 0..1 each; call it every picture */
void controls_rumble(int player, float low, float high);
const char *controls_key_name(int i);
/* a player's game controller as the six controls held (accelerate, brake, left, right, gear up, gear
   down -- as controls_read takes them); 0 if there is none */
int controls_pad(int player, int sw[6]);
/* a player's six controls as they are held now, by keys or by the game controller (as
   controls_read finds them, the triggers and the stick as switches): for a page that takes the
   car's controls as its keys (Screamer 2's two players) */
void controls_held(int player, int sw[6]);
/* the first player's accelerate KEY is held, and the game's setup has its menu look at his controls
   (Screamer 2; as installed it has) */
int controls_menu_accelerate(void);
/* how many players are read from here on (1 .. OS_PLAYERS): a key of a player who is not there
   is free for the first player's spare gear keys */
void controls_players(int n);

/* ---- for the launcher's CONTROLS page (launcher/launcher_controls.c); what it keeps, launcher.controls,
   is read by controls_init ---- */
/* the key (its place) a game's own settings have for a control, and its twin or 0; 0: a joystick's */
int  controls_original_key(int game, int player, int control, int place[2]);
/* is this input (OS_PAD_) what the port's own layout has for this control: 0 no, 1 one of its two, 2 yes */
int  controls_original_pad(int control, int input);
/* what is printed on the key at a place, on this keyboard: capitals, 7 letters at most */
void controls_key_label(int place, char label[8]);
/* the controllers there are, in the order they were connected (CHOICE_DEVICES at most) */
int  controls_devices(control_device *d);
/* While on, no controller works the menus: what is pressed on any of them is the answer of
   controls_captured (OS_PAD_, once; 0: nothing yet). */
void controls_capture(int on);
int  controls_captured(void);

struct os_state;
void controls_rules_state_list(struct os_state *io);   /* the controls' part of a game's state (engine/state.h) */

#endif
