#ifndef OPENSCREAMER_SR_DRAW_EFFECTS_H
#define OPENSCREAMER_SR_DRAW_EFFECTS_H

#include "engine/content_profile.h"
#include "common/scene.h"
#include "screamerrally/sr_sim_drive.h"

int sr_effects_init(const os_rally_paths *paths);
void sr_scene_actor(scene_object *object,const sr_drive *drive,float alpha);
void sr_scene_car_pose(car_pose *p, const sr_drive *d);
void sr_effects_show(float alpha);

/* the state (engine/state.h) */
struct os_state;
void sr_effects_state_list(struct os_state *io);

#endif
