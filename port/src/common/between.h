/*
 * between.h - a race drawn between two of its steps: Screamer and Screamer Rally at Frame Rate 60.
 *
 * The race goes by the steps it has at 50, no more of them and no longer; the pictures come sixty
 * times a second, and each shows the moving objects (g_car) and the camera on their way from
 * where they stood before the last step to where that step put them.  So a picture is at most one
 * step (1/50 s) behind the race, and nothing here is ever read by the race:
 *
 *     between_keep     before a step: where the objects stand, and the camera
 *     between_show     for a picture: the objects on the way, `part` of it (0 .. 1) done ...
 *     between_back     ... and where the step put them again
 *
 * NOTHING IS DRAWN ON THE WAY across a jump: a race begun again or a car put back on the road
 * (between_cut), another camera (its `shot`), an object that was not there before the step, one
 * further off than anything moves in a step, and a puff of smoke that is a new one in the old
 * one's place.
 *
 * Screamer 2 has its own form of the same (s2_race.c): its steps are longer, and it draws between
 * them at every rate.
 */
#ifndef OPENSCREAMER_BETWEEN_H
#define OPENSCREAMER_BETWEEN_H

#include "common/scene.h"
#include "common/view.h"

/* `view` may be NULL (Rally's cameras keep where they were by themselves); `shot` tells one
   camera from another: a number of the game's */
void   between_keep(const camera *view, int shot);
void   between_cut(void);
/* the camera goes over to another shot in a flight, not in a cut */
void   between_flight(int shot);
void   between_show(float part);
void   between_back(void);
camera between_view(const camera *now, int shot, float part);

struct os_state;
void   between_state_list(struct os_state *io);

#endif
