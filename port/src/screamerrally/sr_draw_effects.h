#ifndef OPENSCREAMER_SR_DRAW_EFFECTS_H
#define OPENSCREAMER_SR_DRAW_EFFECTS_H

#include "engine/content_profile.h"
#include "common/scene.h"
#include "screamerrally/sr_sim_drive.h"

int rally_effects_init(const os_rally_paths *paths);
void rally_scene_actor(scene_object *object,const rally_drive *drive,float alpha);
void rally_scene_car_pose(car_pose *p, const rally_drive *d);
void rally_effects_show(float alpha);

#endif
