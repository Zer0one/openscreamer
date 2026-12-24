/* s1_sim_props.h - the objects beside the road that can be hit, and the moving scenery: see s1_sim_props.c */
#ifndef OPENSCREAMER_S1_SIM_PROPS_H
#define OPENSCREAMER_S1_SIM_PROPS_H

#include "common/path.h"
#include "common/scene.h"
#include "common/splines.h"

/*
 * THE MOVING SCENERY (0x15374 sets it up, 0x20944 moves it, 0x20b0c steps
 * along the curve).  ANIMATIONS in MAPnDAT.DTR is rows of
 *     name   speed   spline   sound
 * and each object drives round spline number `spline` of MAPnANM.SPL at
 * `speed` units a second, for ever: buses and a truck over track 1's
 * bridges, a jet, trams, a helicopter, a cable car.  The curve is the same
 * quadratic B-spline over the nodes' handles that the opponents use; the
 * HEIGHT is the nodes' own (+0x0C), run straight from one node to the next;
 * the object faces the way it is going.  Speed 0 = it stands where its spline
 * starts (the AKKNULLA rows, an empty object that only carries a sound).
 * The game moves one only while it is within 52000 units of the camera (so
 * does the port), and not at all with its "animations" option off.
 */
#define ANIMS_MAX 8
typedef struct { int node, half, sound; float u, speed; const gspline *sp; scene_object *obj; } anim;

extern anim g_anim[ANIMS_MAX];
extern int g_nanim;

int props_total(void);
int props_hit(void);
void props_reset(void);
void props_init(const path *r, const char *data, const char *gfxdir, int track);
void props_step(void);
void anims_init(const char *data, const char *gfxdir, int track);
void anims_step(void);

#endif
