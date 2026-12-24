/* viewer.h - the look round a track: see viewer.c */
#ifndef OPENSCREAMER_VIEWER_H
#define OPENSCREAMER_VIEWER_H

#include <SDL.h>
#include <stddef.h>

#include "common/path.h"
#include "common/view.h"

/* who moves the camera: the lap's own path, somebody on foot, somebody flying -- or the game's
   race (Screamer's; a race of Screamer 2 runs while this says RIDE) */
enum { VIEWER_RIDE, VIEWER_WALK, VIEWER_FLY, VIEWER_DRIVE };

typedef struct viewer {
    const path *r;
    camera cam;
    int mode, can_drive, changed;
    float t;                        /* RIDE: how far round, in the path's samples */
    float cam_height, base_pitch;
    float ride_speed;               /* path samples per second */
    int paused;
    float feet, vz;                 /* WALK: height of the feet, fall speed */
    int on_ground;
    int mouse, overhead;
    float overhead_height;
    int new_mode, jump, hop;        /* what this picture's keys ask for */
    float fwd, strafe, lift, gear;
    int demo, shots;
} viewer;

void  viewer_help_drive(void);
void  viewer_help_dev(void);
void  viewer_shot_camera(camera *cam, const path *r, float t0, float cam_height, float base_pitch);
void  viewer_shot_turn(camera *cam);
void  viewer_start(viewer *v, const path *r, float t0, float cam_height, float base_pitch, int can_drive);
void  viewer_picture(viewer *v);
float viewer_walk_test(viewer *v, float dt);
void  viewer_event(viewer *v, const SDL_Event *ev);
int   viewer_key_hidden(SDL_Keycode k);
int   viewer_mouse_free(viewer *v);
void  viewer_key(viewer *v, SDL_Keycode k);
void  viewer_shot(viewer *v, void (*report)(const char *ppm, const camera *cam));
void  viewer_keys(viewer *v, float dt);
void  viewer_move(viewer *v, float dt);
void  viewer_view(const viewer *v, camera *view);
void  viewer_title(const viewer *v, char *title, size_t size);
int   viewer_walk_test_done(viewer *v);

#endif
