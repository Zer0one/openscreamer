#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "common/mesh.h"

/* Host services for the optional private-content check; no frontend needed. */
FILE *os_fopen(const char *path, const char *mode) { return fopen(path, mode); }
void *os_malloc(size_t size) { return malloc(size); }
void *os_calloc(size_t count, size_t size) { return calloc(count, size); }
void os_free(void *ptr) { free(ptr); }

int os_game(void) { return 1; }                     /* (mesh.c asks whose models it reads) */

int main(int argc, char **argv)
{
    const int eye[8][2] = {{1,2},{1,1},{1,-1},{1,-2},{-1,-2},{-1,-1},{-1,1},{-1,2}};
    for (unsigned i=0; i<8; ++i) {
        assert(mesh_rally_body_view(eye[i][0], 0, eye[i][1]) == i);
        assert(mesh_rally_body_view(eye[i][0], -1, eye[i][1]) == i+8);
    }
    vec3 vertices[] = {{3, 4, 0}, {0, 0, -12}};
    mesh m = {.nvert=2, .vert=vertices};
    assert(mesh_reach(&m) == 12); /* No animated parts: the old result was zero. */
    vec3 rest[] = {{0, 0, 3}};
    int16_t frame[12] = {0}; frame[9] = 20;
    m.nparts=1; m.nframes=1; m.part[0].vcount=1;
    m.part[0].rest_vert=rest; m.part[0].frame=frame;
    assert(mesh_reach(&m) == 23); /* Moving-part translation must still count. */
    for (int i=1; i<argc; i++) {
        mesh *loaded=calloc(1,sizeof *loaded);
        assert(loaded && mesh_load_race_vehicle(loaded,argv[i]) == 0);
        float radius=mesh_reach(loaded);
        assert(radius > 0 && isfinite(radius));
        for (int v=0; v<loaded->nvert; v++) {
            const vec3 *p=loaded->vert+v;
            assert(hypot(hypot(p->x,p->y),p->z) <= radius+.001);
        }
        printf("%s: %.3f\n",argv[i],radius);
        /* Loaded geometry is process-owned in this short optional test. */
    }
    return 0;
}
