#ifndef OPENSCREAMER_SR_SOUND_H
#define OPENSCREAMER_SR_SOUND_H

#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_drive.h"

/* The setup callback uses logical voice zero. Its restart flag only stops
 * the previous handle if it is still playing the same sample (0xa8b64). */
typedef struct {int enabled,handle,sample;} rally_menu_audio;

extern struct rally_sound {int sample,rate,volume;} rally_sound[128];
extern int rally_engine_voice[RALLY_ENTRANTS];
extern int rally_sound_on,rally_audio_registered,rally_trace_contacts;
extern int rally_fx_master;

void rally_set_fx_master(int level);
void rally_audio_reset_distances(void);
void rally_audio_table(const char *file);
void rally_menu_audio_play(rally_menu_audio *audio,rally_menu_cue cue);
void rally_audio_start(int track);
void rally_audio_tick(const rally_chase_pose *eye,const rally_chase_pose *second);
void rally_audio_pause(int paused);

#endif
