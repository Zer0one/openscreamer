/*
 * sr_draw_world.c - Rally's walk through the scene.  Its order, its visibility, its projection
 * of a polygon.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "common/detail.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/mesh.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/shadows.h"
#include "common/view.h"
#include "common/draw_order.h"
#include "common/draw_transform.h"
#include "screamerrally/sr_draw_world.h"

typedef struct {
    int id;
    int tie;
    int16_t weight;
} sr_draw_entry;

static int sr_draw_order(const void *left, const void *right)
{
    const sr_draw_entry *a = left, *b = right;
    return a->weight == b->weight ? a->tie - b->tie : a->weight - b->weight;
}

/* The port's Ultra (common/detail.c): 1, the squares listed for the camera's own and for those within
   ULTRA_REACH of it; 2, those left to the authors.  Kept until the camera is in another square. */
static const uint8_t *listed_near(const camera *cam)
{
    static uint8_t near_by[256*256];
    static const uint8_t *of;
    static int from, track;
    const int x0=(int)cam->x, z0=(int)cam->y, at=((z0+0x100000)>>13&0xffff)<<16|((x0+0x100000)>>13&0xffff);
    if (of==g_scene->rally_map && from==at && track==g_scenery_track) return near_by;
    of=g_scene->rally_map; from=at; track=g_scenery_track;
    memset(near_by,0,sizeof near_by);
    for (int dz=-ULTRA_REACH; dz<=ULTRA_REACH; dz++) for (int dx=-ULTRA_REACH; dx<=ULTRA_REACH; dx++) {
        if (dx*dx+dz*dz>ULTRA_REACH*ULTRA_REACH+1) continue;
        const uint8_t *cells;
        const int count=scene_rally_visible_cells(g_scene,x0+dx*8192,z0+dz*8192,&cells);
        for (int i=0; i<count; i++) { const uint32_t code=scene_cell_word(cells+4*i); near_by[(code>>16&255)<<8|(code&255)]=1; }
    }
    detail_except(near_by);
    return near_by;
}

void sr_draw_world(const camera *cam, const scene_object *actors, int nactor)
{
    static sr_draw_entry entries[SCENE_MAX_OBJ + MAX_CARS];
    const int pieces = g_scene ? g_scene->count : 0;     /* (none: a page of the menu without a room, S2 STARTL 0x75300) */
    int angles[3] = {rally_turn_index(cam->pitch),rally_turn_index(cam->yaw+(float)M_PI*.5f),rally_turn_index(-cam->roll)};
    draw_rotation camera_axes = rotation_make(angles), view = rotation_inverse(&camera_axes);
    const int16_t *turn = turn_table[2047-angles[1]];
    int far_z = g_rally_track_far, end = -far_z-4096;
    /* (the port's Ultra: as much to the sides as the originals' 57433 is to their depth) */
    const int64_t side = g_ultra ? (int)(-end*1.0238341) : 57433;
    scene_axis xbounds=scan_axis((int)cam->x,(int)((-side*turn[1]+(int64_t)end*turn[0])>>14),(int)((side*turn[1]+(int64_t)end*turn[0])>>14));
    scene_axis zbounds=scan_axis((int)cam->y,(int)(((int64_t)end*turn[1]+side*turn[0])>>14),(int)(((int64_t)end*turn[1]-side*turn[0])>>14));
    const uint8_t *cells = NULL;
    int cell_count = !pieces ? 0 : scene_rally_visible_cells(g_scene,(int)cam->x,(int)cam->y,&cells), cell_index = 0;
    if (g_ultra==ULTRA_WIDE) cell_count=0;
    const uint8_t *near_by = g_ultra==ULTRA_LISTS && pieces ? listed_near(cam) : NULL;
    uint64_t range = (uint64_t)(far_z+8192)*(far_z+8192)>>3;
    int extent = rally_view_bottom();
    int center = g_mirror_pass ? (int)(extent*.65) : g_rally_projection_centre;
    int count = 0;
    for (int id = 0; id < pieces + nactor; id++) {
        int dynamic = id >= pieces;
        const scene_object *so = dynamic ? &actors[id-pieces] : &g_scene->obj[id];
        if (!so->m || (dynamic ? so == g_hide || (g_hide && so->shadow_owner == g_hide) : !layer_wanted(so))) continue;
        if (!dynamic) {
            int x = so->cell & 255, z = so->cell >> 8;
            if (x<xbounds.first_cell || x>xbounds.last_cell || z<zbounds.first_cell || z>zbounds.last_cell) continue;
            uint32_t code = (uint32_t)z<<16 | (unsigned)x;
            if (cell_count) {
                while (cell_index<cell_count && scene_cell_word(cells+4*cell_index)<code) cell_index++;
                if ((cell_index==cell_count || scene_cell_word(cells+4*cell_index)!=code) && !(near_by && near_by[z<<8|x]==1)) continue;
            }
        }
        if (so->z <= -1.0e6f) continue;                 /* (Screamer 2: put away until it is wanted) */
        scene_object shadow;
        if (so->shadow_owner) {
            if (!place_scene_shadow(&shadow,so,cam)) continue;
            so = &shadow;
        }
        int dx = (int)so->x - (int)cam->x, dy = (int)so->y - (int)cam->y, dz = (int)so->z - (int)cam->z;
        if (dynamic && !dynamic_in_bounds((int)so->x,(int)so->y,xbounds,zbounds)) continue;
        uint32_t units=scene_distance(dx,dy,dz);
        const int delta[3] = {dx,dz,dy};
        int reach = far_z;
        if (near_by && !dynamic && near_by[so->cell]==2) {
            reach = (int)(far_z/ULTRA_FAR);
            if (units>=(uint64_t)(reach+8192)*(reach+8192)>>3) continue;
        }
        if (units>=range || !sphere_in_view(delta,&view,so->m->rally_scene_radius,reach,g_s,g_mirror_pass,center>>1,extent>>1)) continue;
        /* The low word of the DOS sort key is the insertion offset. Within
         * each cell layer 1 precedes layer 0. Dynamic effects follow scenery,
         * then each driver's shadow is inserted just before its body. */
        int tie;
        if (dynamic) {
            const scene_object *owner = so->shadow_owner;
            int slot = id-pieces;
            if (owner || so->pose)
                slot = MAX_CARS + 2*(owner ? (int)(owner-actors) : slot) + (owner == NULL);
            tie = INT32_MAX-3*MAX_CARS + slot;
        } else {
            tie = so->cell*(2*SCENE_MAX_OBJ)+(1-so->layer)*SCENE_MAX_OBJ+id;
        }
        entries[count++] = (sr_draw_entry){id,tie,scene_weight((uint32_t)units,so->m->rally_scene_bias,dynamic)};
    }
    qsort(entries, (size_t)count, sizeof *entries, sr_draw_order);
    for (int i = 0; i < count; ++i) {
        int id = entries[i].id;
        int dynamic = id >= pieces;
        const scene_object *so = dynamic ? &actors[id-pieces] : &g_scene->obj[id];
        draw_object(so,id,cam);
    }
}
