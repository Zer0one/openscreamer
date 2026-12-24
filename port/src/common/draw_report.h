/* draw_report.h - what is on a picture, as a list: see draw_report.c */
#ifndef OPENSCREAMER_DRAW_REPORT_H
#define OPENSCREAMER_DRAW_REPORT_H

#include "common/scene.h"
#include "common/view.h"

void draw_report(const char *ppm, const camera *cam, const scene_object *player,
                 const char *(*what)(const scene_object *o, int *k));

#endif
