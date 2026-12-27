/* settings.h - openscreamer.cfg and the picture's size: see settings.c */
#ifndef OPENSCREAMER_SETTINGS_H
#define OPENSCREAMER_SETTINGS_H

extern struct cfg { int res, diff, laps, speech, music, starting, vol_cd, vol_fx, vol_mu, detail, game, backend, track, car, music_from; } g_cfg;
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
/* SCREAMER'S MUSIC: the CD's audio tracks, or the sound card's songs (FM).  Its SETUP chose between
   the two with the music card ("CD ROM"); Screamer 2 and Screamer Rally have the CD's tracks and
   nothing else, whatever is chosen (docs/NOTES.md 35).  Kept in the
   settings file (music_from=) and taken for one run from the switch OS_MUSICFROM.  Tracks that are
   not there are told as a game starts (host/session.c, session_music_tell). */
enum { MUSIC_FROM_CD, MUSIC_FROM_FM };
int  music_from(void);                  /* MUSIC_FROM_: the run's switch, else the settings file's */
const char *music_from_word(int from);  /* "cd", "fm" */
/* the song that plays is a track of the disc (screamer/s1_sound.c says so, and has it in its state):
   the CD volume is the track's alone and the MU volume the card's songs' alone, as in the game */
extern int g_music_disc;

struct os_state;
void settings_state_list(struct os_state *io);   /* the settings' part of a game's state (engine/state.h) */

#endif
