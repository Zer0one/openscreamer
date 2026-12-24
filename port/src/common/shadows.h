/* shadows.h - a car's shadow as an object of the scene: see shadows.c */
#ifndef OPENSCREAMER_SHADOWS_H
#define OPENSCREAMER_SHADOWS_H

#include "common/mesh.h"
#include "common/scene.h"
#include "common/view.h"

extern mesh g_shadow_mesh;
extern int g_shadow_ok;

int place_scene_shadow(scene_object *placed, const scene_object *so, const camera *cam);
scene_object *shadow_new(const scene_object *owner);
void shadow_follow(scene_object *s, const scene_object *car);

#endif
