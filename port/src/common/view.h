/* view.h - the camera and the lens: see view.c */
#ifndef OPENSCREAMER_VIEW_H
#define OPENSCREAMER_VIEW_H

#include <stdlib.h>
#include "host/port.h"
#include "common/raster.h"

typedef struct { float x, y, z, yaw, pitch, roll; } camera;   /* roll: + = right side up */

/*
 * THE GAME'S LENS.  A point is projected as
 *     screen = centre + coordinate * 128 / depth          (0xd7493: `shl eax,7`
 *                                                          then a divide)
 * in 320x200 pixels, the same 128 for both axes -- about 103 degrees across.
 * And the centre is not the middle of the screen: the view is set up with
 * 0x4c610(320, height, height * 0.65), so the eye line sits 65% of the way
 * down (row 130 of 200), leaving more picture above the road than below.
 * The port once used a 50-degree lens centred on the screen; everything
 * looked closer than in the original (Danik), and that was why.
 */
#define GAME_FOCAL 128.0f
/* how far down the picture the eye line is: 0.65 (0x4f6c4's third argument in both games);
   OS_EYE to try another -- Screamer 2's picture measured about 0.675 against the original's */
#define EYE_LINE (getenv("OS_EYE") ? (float)atof(getenv("OS_EYE")) : 0.65f)

/*
 * HOW FAR THE GAME DRAWS -- its DETAIL option (OPTIONS' first line, 0x1d2b4).
 *
 * Two limits, both the engine's own:
 *   - a piece is kept only within 52000 units of the camera (FUN_00083164:
 *     dist^2 >> 2 < 676000000);
 *   - every polygon is then CUT OFF at a depth in front of the camera, the
 *     far plane.  0x8baa4 writes that depth into seven compare instructions
 *     of the face routine (0x839af...: a face wholly beyond it is dropped,
 *     one that straddles it goes to the clipper), and it comes from the table
 *     at 0x21d4, one number per detail level:
 *         LOW 27808      MID 27808      HI 43808
 *     LOW differs from MID in one more thing: the moving scenery (buses,
 *     trams, the jet) is not loaded at all (0x15374: `0 < detail`).
 *
 * ULTRA is the port's own fourth level: in Screamer no far plane, and pieces
 * kept out to a fixed 140000 units; in the sequels see common/detail.h.
 */
#define DRAWDIST_ORIGINAL 52000.0f
#define DRAWDIST_FAR      140000.0f

extern float g_cy;
extern int g_vh;
extern float g_drawdist;
extern float g_far_z;
extern int g_detail;
extern float g_focal_x, g_focal_y;
extern float g_lens_back, g_near_z;
extern float g_vc, g_vs, g_vcp, g_vsp;
extern float g_vcr, g_vsr;

void lens_set(int behind, float focal);
void view_setup(const camera *cam);
void view_direction(float dx, float dy, float dz, vtx *o);
void to_view(const float w[3], vtx *o);
float wrap_pi(float a);

struct os_state;
void view_state_list(struct os_state *io);   /* the view's part of a game's state (engine/state.h) */

float half_turn(float a);
float value_between(float a, float b, float t);
float angle_between(float a, float b, float t);

#endif
