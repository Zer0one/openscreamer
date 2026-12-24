#ifndef OPENSCREAMER_SR_WORLD_H
#define OPENSCREAMER_SR_WORLD_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *data;
    size_t size;
} sr_world_bytes;

/* The caller owns the track files for the lifetime of this race. */
typedef struct {
    sr_world_bytes mmp, objects, offsets;
    const uint8_t *last_direction, *last_wall;
    unsigned flags;
} sr_world_map;

int sr_world_map_init(sr_world_map *map, sr_world_bytes mmp, sr_world_bytes unr);
int sr_map_ground(const sr_world_map *map, int only, int x, int z,
                     int *height, int normal[3], int *kind);
int sr_map_nearest(sr_world_map *map, int walls, int x, int z, float record[7]);

#endif
