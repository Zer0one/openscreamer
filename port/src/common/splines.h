/* splines.h - the tables of the .DTR files and the .SPL splines: see splines.c */
#ifndef OPENSCREAMER_SPLINES_H
#define OPENSCREAMER_SPLINES_H

#include <stdint.h>
#include "common/mesh.h"

#define SPL_NODES_MAX 96
typedef struct { int n, start; int32_t node[SPL_NODES_MAX][14]; } gspline;

void opp_curve(const float A[2], const float B[2], const float C[2], float u, float pos[2], float der[2]);
int dtr_rows(const char *file, const char *section, char rows[][8][24], int max);
int splines_load(const char *file, gspline *out, int max);
int mesh_by_name(mesh *m, const char *gfxdir, const char *name);

#endif
