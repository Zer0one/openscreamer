/* s1_race_camera.h - Screamer's cameras: see s1_race_camera.c */
#ifndef OPENSCREAMER_S1_RACE_CAMERA_H
#define OPENSCREAMER_S1_RACE_CAMERA_H

#include "common/view.h"

#define S1_CRASH_VIEW 4

/*
 * THE GAME'S CAMERAS (0x19e68 picks one by the number at camera +0x88; the
 * camera record is at 0x10a1c: position, then pitch / heading / lean).
 *
 *   view  routine            behind  above  looks down
 *    9    0x1a3a8(.., 0)      1700    300     7.2 deg     far chase
 *    1    0x1a3a8(.., 1)      1300    300    10.8 deg     near chase
 *    6    0x1a3a8(.., 2)      1400    100     7.2 deg     low chase
 *    0    0x1a2ac               --  camera_hi   --        bumper cam
 *    3    0x1a620             the trackside cameras of MAPnRPL.SPL (s1_trackside_camera)
 *    8    0x1aeb4             the intro's cameras at the posts of MAPnCAM.SPL (intro_cam_car)
 *
 * The chase views put the camera `behind` units back along the car's heading
 * and  car height + above - behind * sin(pitch)  up, where the camera's
 * heading, LEAN and pitch each ease towards the car's (stiffness 0x51) -- so
 * on a banked road the whole picture leans with the car.  The view from the
 * car sits `camera_hi` (TRACK_DATA in MAPnA.DTR; 300 on track 1) above the
 * car's origin and turns rigidly with it, drift angle included.
 */
/* `look`: added to the car's own nose-up (0x10090c, 0x100914: a whole turn less 7.2 and 10.8 degrees) */
typedef struct { const char *name; float behind, above; double look; int incar, height, cockpit; } s1_cam_view;
#define S1_PLAYER_VIEWS 4

extern const s1_cam_view g_views[];
extern int g_view;
extern float g_camera_hi;
extern struct swoop { int on; float x, y, z, yaw, pitch, lean; } g_swoop;      /* (the angles as the camera's record has them) */

void s1_camera_step(void);               /* one 1/50 s step: the view, and what is left of a flight to it */
void s1_chase_camera(camera *cam);
void s1_swoop_start(const camera *from, const camera *now);
void s1_swoop_add(camera *cam);
void s1_view_change(int to);
int  s1_view_now(void);
int  s1_view_next(int view);              /* the one after it, for a key that goes through them */
void s1_view_start(void);                /* a race begins: the view it starts in */
void s1_view_choose(int to);             /* the player's: also while the camera flies */
void s1_view_pose(camera *cam);
void s1_trackside_init(const char *data, int track);
int s1_trackside_camera(camera *cam, int *post);

struct os_state;
void s1_camera_state_list(struct os_state *io);   /* the race cameras' part of Screamer's state (engine/state.h) */

#endif
