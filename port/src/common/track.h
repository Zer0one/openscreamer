/* track.h - what is under a point of the track: see track.c */
#ifndef OPENSCREAMER_TRACK_H
#define OPENSCREAMER_TRACK_H

#include "common/scene.h"

extern int g_pick_mat;
extern int g_pick_obj;
extern int g_under_obj;
extern int under_first[256 * 256 + 1];
extern int *under_obj;
extern float g_wall_in[SCENE_MAX_WALL];

int surface_pick(float x, float y, float ref, int below, float *out);
int surface_z(float x, float y, float ref, float *out);
void describe_under_crosshair(void);
int piece_covers(const scene_object *so, float x, float y);
void under_index(void);
int track_under(float x, float y, int want_height, float *out);
int on_track(float x, float y);
void slope_tilt(float yaw, float *pitch, float *roll);
void walls_prepare(void);
const scene_wall *nearest_wall(float x, float y);
const scene_dir *nearest_dir(float x, float y);

int car_ground(const mesh *mm, float x, float y, float ref, float yaw, float *z, float *pitch, float *roll);
int track_data_read(const char *file, int v[11]);

struct os_state;
void track_state_list(struct os_state *io);   /* the track's part of a game's state (engine/state.h) */

#endif
