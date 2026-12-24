/* path.h - the road's centre line, for the cameras and the robot driver: see path.c */
#ifndef OPENSCREAMER_PATH_H
#define OPENSCREAMER_PATH_H

#include "common/raster.h"
#include "common/scene.h"
#include "common/view.h"

typedef struct {
    float p[MAX_SAMPLES][3];
    int   count;
} path;

int path_build(path *r, const char *file);
void path_from_road(path *r, const scene *sc);
void path_drape(path *r);
void path_at(const path *r, float t, float cam_height, camera *cam);
int path_nearest(const path *r, float x, float y);

#endif
