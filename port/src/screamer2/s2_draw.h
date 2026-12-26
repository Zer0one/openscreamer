/* s2_draw.h - Screamer 2's race as it is seen: see s2_draw.c */
#ifndef OPENSCREAMER_S2_DRAW_H
#define OPENSCREAMER_S2_DRAW_H

#include <stdint.h>
#include "common/backdrop.h"
#include "common/draw.h"
#include "common/mesh.h"
#include "common/scene.h"
#include "common/view.h"
#include "screamer2/s2_sim.h"

/*
 * SCREAMER 2's CARS, as far as it goes: one of each team standing on the road.
 * The container is CARS<team 1-4><condition & 1><colours> (0x2f9dd), the car in it
 * AUTO<1-5> with a material library of its own (AUTOn.MLB; AUTOn.WLB is the same for the
 * program's 8 MB version, 0x11f14c).  Every palette of the game has the same first 120
 * colours and the cars' pictures use only those, so the track's palette serves.
 * The object is built like Screamer's: MV_mauto, fauto, rauto, four tyres, four hubs.
 */
#define S2_CARS 4
#define S2_PUFFS 48
#define S2_SPARKS 60
/* the obstacles (cones ...): a mesh for each name the track's list has, an object for each */
#define S2_OBST 64
/* the track's animations (birds ...): s2_sim.c says which are to be seen and where */
#define S2_ANIMS 24

extern uint8_t g_s2_dark[2][256];
extern int g_s2_dark_ok;
extern mesh g_s2_car[S2_CARS];
extern car_pose g_s2_pose[S2_CARS];
extern scene_object *g_s2_obj[S2_CARS];
extern int g_s2_on;
extern reflection_slide g_s2_slide[S2_CARS];
extern rally_reflection_motion g_s2_reflection[S2_CARS];
extern scene_object *g_s2_shadow[S2_CARS];
extern int g_s2_mirror_on, g_s2_mirror_frame_ok;
extern s2_camera_state g_s2_mir_was, g_s2_mir_is;
extern int g_s2_mir_was_ok, g_s2_mir_is_ok;
extern mesh g_s2_smoke[2], g_s2_tri[2];
extern scene_object *g_s2_puff[S2_PUFFS], *g_s2_spark[S2_SPARKS];
extern int g_s2_npuff, g_s2_nspark;
extern int g_s2_obst_kinds, g_s2_obst_base, g_s2_nobst;
extern char g_s2_obst_dir[512];
extern scene_object *g_s2_obst[S2_OBST];
extern struct s2_spark_was { int on; s2_spark s; } g_s2_spark_was[S2_SPARKS], g_s2_spark_is[S2_SPARKS];
extern struct s2_obst_was { int on; s2_obstacle s; } g_s2_obst_was[S2_OBST], g_s2_obst_is[S2_OBST];
extern scene_object *g_s2_anim[S2_ANIMS];
extern int g_s2_nanimobj;
extern struct s2_anim_was { int on; s2_anim s; } g_s2_anim_was[40], g_s2_anim_is[40];
extern const int g_s2_views[5];
extern int g_s2_view;

void s2_dark_make(void);
const uint8_t *s2_seen_cells(const camera *cam);
void s2_env_slide(const camera *cam);
int   s2_draws_as_dos(void);          /* the software race picture by the originals' own sums */
float s2_half_turn(float a);
float s2_between(float a, float b, float t);
float s2_angle_between(float a, float b, float t);
void s2_race_show(float t);
void s2_camera_show(camera *cam, float t);
void s2_render(const camera *cam, const sky *sk);
void s2_blend_make(const int smoke[3], const int dust[3]);

struct os_state;
void s2_draw_state_list(struct os_state *io);

#endif
