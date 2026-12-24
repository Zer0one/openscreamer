/* s1_race_camera.h - Screamer's cameras: see s1_race_camera.c */
#ifndef OPENSCREAMER_S1_RACE_CAMERA_H
#define OPENSCREAMER_S1_RACE_CAMERA_H

#include "common/view.h"

#define CRASH_VIEW 4

/*
 * THE GAME'S CAMERAS (0x19e68 picks one by the number at camera +0x88; the
 * camera record is at 0x10a1c: position, then pitch / heading / lean).
 *
 *   view  routine            behind  above  looks down
 *    9    0x1a3a8(.., 0)      1700    300     7.2 deg     far chase
 *    1    0x1a3a8(.., 1)      1300    300    10.8 deg     near chase
 *    6    0x1a3a8(.., 2)      1400    100     7.2 deg     low chase
 *    0    0x1a2ac               --  camera_hi   --        bumper cam
 *    3    0x1a620             the trackside cameras of MAPnRPL.SPL (trackside_camera)
 *    8    0x1aeb4             the intro's cameras at the posts of MAPnCAM.SPL (intro_cam_car)
 *
 * The chase views put the camera `behind` units back along the car's heading
 * and  car height + above - behind * sin(pitch)  up, where the camera's
 * heading, LEAN and pitch each ease towards the car's (stiffness 0x51) -- so
 * on a banked road the whole picture leans with the car.  The view from the
 * car sits `camera_hi` (TRACK_DATA in MAPnA.DTR; 300 on track 1) above the
 * car's origin and turns rigidly with it, drift angle included.
 */
typedef struct { const char *name; float behind, above, down; int incar, height, cockpit; } cam_view;
#define PLAYER_VIEWS 4

extern const cam_view g_views[];
extern int g_view;
extern float g_camera_hi;
extern struct swoop { int on; float x, y, z, yaw, pitch, roll; } g_swoop;

void chase_step(void);
void chase_camera(camera *cam);
void swoop_start(const camera *from, const camera *now);
void view_change(int to);
void swoop_step(void);
void view_pose(camera *cam);
void trackside_init(const char *data, int track);
int trackside_camera(camera *cam);

#endif
