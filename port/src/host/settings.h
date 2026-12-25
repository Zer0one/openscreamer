/* settings.h - openscreamer.cfg and the picture's size: see settings.c */
#ifndef OPENSCREAMER_SETTINGS_H
#define OPENSCREAMER_SETTINGS_H

extern struct cfg { int res, diff, laps, speech, music, starting, vol_cd, vol_fx, vol_mu, detail, game, backend, track, car; } g_cfg;
extern char **g_argv;
extern int g_argc;
extern int g_dev;

void cfg_save(void);
void cfg_key_names(int game, char key[6][40]);   /* a game's key_accelerate= ... lines, "" without one */
const char *res_name(const char *low);
void res_started(void);
void res_fail(const char *why);
void res_init(void);
void part_begin(int argc, char **argv);   /* what every part of every game begins with */
void volumes_apply(float fade);

struct os_state;
void settings_state_list(struct os_state *io);   /* the settings' part of a game's state (engine/state.h) */

#endif
