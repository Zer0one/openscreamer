#ifndef OPENSCREAMER_SR_SOUND_H
#define OPENSCREAMER_SR_SOUND_H

#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_drive.h"

/* The setup callback uses logical voice zero. Its restart flag only stops
 * the previous handle if it is still playing the same sample (0xa8b64). */
typedef struct {int enabled,handle,sample;} sr_menu_audio;

extern struct sr_sound {int sample,rate,volume;} sr_sound[128];
extern int sr_engine_voice[SR_ENTRANTS];
extern int sr_sound_on,sr_trace_contacts;
extern int sr_fx_master;

void sr_set_fx_master(int level);
void sr_audio_reset_distances(void);
void sr_audio_table(const char *file);
void sr_menu_audio_play(sr_menu_audio *audio,sr_menu_cue cue);
void sr_audio_start(int track);
void sr_audio_tick(const sr_chase_pose *eye,const sr_chase_pose *second);
void sr_audio_pause(int paused);

/* the state (engine/state.h) */
struct os_state;
void sr_sound_state_list(struct os_state *io);

#endif
