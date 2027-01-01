/* settings.h - openscreamer.cfg and the picture's size: see settings.c */
#ifndef OPENSCREAMER_SETTINGS_H
#define OPENSCREAMER_SETTINGS_H

extern struct cfg { int res, diff, laps, speech, music, starting, vol_cd, vol_fx, vol_mu, detail, game, backend, track, car, music_from, mix_cd, mix_fx, mix_fm, network_fixes, logo, view, radar, detail_seen; } g_cfg;
extern char **g_argv;
extern int g_argc;
extern int g_dev;

void cfg_save(void);
void cfg_key_names(int game, char key[6][40]);   /* a game's key_accelerate= ... lines, "" without one */
const char *res_name(const char *low);
void res_started(void);
void res_fail(const char *why);
void res_init(void);
int  res_asked(void);
void part_begin(int argc, char **argv);   /* what every part of every game begins with */
void volumes_apply(float fade);
void volumes_menu(void);
/* SCREAMER'S MUSIC: the CD's audio tracks, or the sound card's songs (FM).  Its SETUP chose between
   the two with the music card ("CD ROM"), and the one chosen was all it played: CD and FM here.  AUTO,
   the port's own and the default, is the CD's tracks where they are and the songs where they are not.
   Screamer 2 and Screamer Rally have the CD's tracks and nothing else, whatever is chosen
   (docs/NOTES.md 35).  Kept in the settings file (music_from=) and taken for one run from the switch
   OS_MUSICFROM.  Tracks that are not there are told as a game starts (host/session.c, session_music_tell). */
enum { MUSIC_FROM_AUTO, MUSIC_FROM_CD, MUSIC_FROM_FM, MUSIC_FROMS };
int  music_from(void);                  /* MUSIC_FROM_: the run's switch, else the settings file's */
const char *music_from_word(int from);  /* "auto", "cd", "fm" */
/* The chip of the sound card that SCREAMER's songs are for, as SETUP's list of cards had it: the OPL2 of
   a Sound Blaster, the OPL3 of a Sound Blaster 16, in stereo, or the wavetable chip of an AWE32 or of a Gravis
   UltraSound, which need files of the player's (common/music_awe32.h, music_gravis.h).  From the switch OS_MUSICCARD=opl2|opl3|awe32|gravis (the core's Screamer:
   Music), asked as a song begins; OPL2 without it. */
enum { MUSIC_CARD_OPL2, MUSIC_CARD_OPL3, MUSIC_CARD_AWE32, MUSIC_CARD_GRAVIS };
int  music_card(void);
/* THE NETWORK GAME'S FIXES: 1, the faults of the originals' own network game are corrected; 0, it is
   as they have it.  Kept in the settings file (network_fixes=0) and taken for one run from the switch
   OS_NETFIXES.  A game asks when its player starts a network game, and all who play follow that one. */
int  network_fixes(void);
/* THE DAMAGED CAR'S FIX: 1, a spring whose easing the originals read past the end of their table, where
   what stands there is no such number, takes the table's last; 0, it is as they have it, and Screamer 2 and
   Rally may throw a damaged car off the track for good.  Kept in launcher.cfg (damaged_car_fix=0; Rally has a settings file of its own) and taken
   for one run from the switch OS_CARFIX.  A race asks as it begins; a replay and a ghost have their own race's
   (common/replay_mark.h), and in a network game all follow the player who starts it. */
int  damaged_car_fix(void);
/* THE STEPS A SECOND of a race, whatever the Frame Rate.  In the originals a step is as long as its picture's
   time, so the cars were those of the PC: Screamer 30 or 50, Screamer 2 20, 30 or 40, Screamer Rally 30, 40 or
   50, and 30 if nothing is chosen, a fast PC of the day (s1_race.c, s2_race.c, sr_race.c).
   Kept in launcher.cfg (screamer_physics=50, screamer2_physics=20 or 40, rally_physics=40 or 50) and taken for
   one run from the switches OS_S1PHYSICS, OS_S2PHYSICS and OS_RALLYPHYSICS.  In a network game all follow the player who starts it. */
int  screamer_physics(void);
int  screamer2_physics(void);
int  rally_physics(void);
int  screamer_physics_of(int steps);        /* a number as it is taken: one of the two ... */
int  screamer2_physics_of(int steps);
int  rally_physics_of(int steps);           /* ... or of the three, 30 for any other */
/* THE 3DFX LOGO (common/glide/logo.c): 1, shown as a game starts in 3Dfx, where its file is there; 0,
   never.  Kept in openscreamer.cfg, for every game (logo_3dfx=0), and taken for one run from the switch OS_3DFXLOGO. */
int  logo_3dfx(void);
/* THE VIEW A RACE STARTS IN: 0, the one the player used last, as in the originals; 1 to 4, that of F1
   to F4.  Kept in launcher.cfg (default_view=) and taken for one run from the switch OS_DEFAULTVIEW (the
   core's Default View).  A race asks as it begins; one that starts in a view so named leaves the
   player's own, which each game keeps, as it was. */
int  default_view(void);
/* THE CONTROLLERS' RUMBLE of the program with a window: 0, they are never told to shake (launcher.cfg,
   rumble=0).  The core has its own option for it, in its controllers' file as here. */
int  gamepad_rumble(void);
/* SCREAMER RALLY'S STEERING SENSITIVITY, a player's (0, 1): 0, as the game's CONTROLS.CFG has it, which
   without a DOS joystick is the original's MEDIUM; 8, its LOW; 12, its HIGH -- tenths of the stick's way,
   the numbers its SETUP writes (ST.EXE 0x11e70).  From the switch OS_RALLYSTEER="first,second" (the
   core's two Steering Sensitivity options); taken where the controls are read anew, controls_init. */
int  rally_steering(int player);
/* THE PORT'S MIXER (common/sound.c, g_mixer): the disc's tracks, the effects and the FM songs, each in
   percent over the game's own volumes.  Kept in openscreamer.cfg, for the three games (mixer_cd=, mixer_fx=, mixer_fm=)
   and taken for one run from the switch OS_MIXER="cd,fx,fm".  mixer_step: the value before (-1) or
   after (1) this one of those the options offer, and round. */
#define MIXER_MOST 200
void mixer_apply(void);
int  mixer_step(int percent, int by);
/* the song that plays is a track of the disc (screamer/s1_sound.c says so, and has it in its state):
   the CD volume is the track's alone and the MU volume the card's songs' alone, as in the game */
extern int g_music_disc;

struct os_state;
void settings_state_list(struct os_state *io);   /* the settings' part of a game's state (engine/state.h) */

#endif
