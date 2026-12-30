/* draw.h - an object of the scene: placed, turned, its faces sent to the filler: see draw.c */
#ifndef OPENSCREAMER_DRAW_H
#define OPENSCREAMER_DRAW_H

#include "common/materials.h"
#include "common/mesh.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/view.h"

/*
 * CARS.  AUTOnn.3DX in the track's container: twelve blocks -- body, nose,
 * tail, four tyres, four hubs, and one untextured block -- each carrying its
 * own position (mesh.c applies it), so the loaded mesh is a whole car standing
 * on y = 0 with its nose towards local -Z (see s1_player_sync).  Their materials are records in the
 * track's own MAPn.MLB, like everything else.
 */
#define MAX_CARS MAX_OBJS       /* cars, and the props and moving scenery too */
/*
 * HOW FAR A CAR'S REFLECTIONS HAVE SLID (0xb0040, every time the engine draws the object): its
 * move since it was last drawn, turned into the camera's axes, times 0xb04a8 (s2_env_rate) is
 * added to two sums kept with the object (+0x30, +0x38: the original camera's X and Z); each sum
 * to the nearest whole number, of 256, is taken from that axis's coordinate of the reflection
 * (127 + 127 r - it).  Screamer 1's engine does the same; the port's Screamer 1 slides by the
 * distance driven alone (env_scroll), as before.
 */
typedef struct { float sum[2], last[3]; int have; } reflection_slide;

extern int g_layer;
extern scene_object g_car[MAX_CARS];
extern int g_ncar;
extern const scene_object *g_hide;
extern int g_show_edges;
extern int g_guide_n;
extern float (*g_guide)[3];

int rally_view_bottom(void);
unsigned rally_project_cached(float x, float y, float z, float projected[3]);
int rally_reject_near_face(const vtx *in, int count, int radius);
void emit_face(const vtx *in, float prj[][3], int nc, unsigned any, const material *m, int id);
void draw_poly_view(const vtx *in, int n, const material *m, int id);
void place(const scene_object *so, float c, float s, const vec3 *l, float out[3]);
int layer_wanted(const scene_object *so);
int rally_load_visibility(void);
int rally_turn_index(float quantized);
void draw_object(const scene_object *so, int id, int pass, const camera *cam);
void draw_scene_forget(void);       /* another scene stands where the one drawn last did */
void draw_guides(void);
void car_reflection_slide(reflection_slide *slide, const scene_object *object, car_pose *pose, const camera *cam, float rate);

struct os_state;
void draw_state_list(struct os_state *io);   /* the moving objects' part of a game's state (engine/state.h) */

/* how many times as far a vehicle keeps its nearer versions: 1 in a race, 3 in Screamer 2's menu (0x38540) */
extern int g_vehicle_reach;
#endif
