#ifndef OPENSCREAMER_RALLY_WORLD_H
#define OPENSCREAMER_RALLY_WORLD_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *data;
    size_t size;
} rally_world_bytes;

/* The caller owns the track files for the lifetime of this race. */
typedef struct {
    rally_world_bytes mmp, objects, offsets;
    const uint8_t *last_direction, *last_wall;
    unsigned flags;
} rally_world_map;

int rally_world_map_init(rally_world_map *map, rally_world_bytes mmp, rally_world_bytes unr);
int rally_map_ground(const rally_world_map *map, int only, int x, int z,
                     int *height, int normal[3], int *kind);
int rally_map_nearest(rally_world_map *map, int walls, int x, int z, float record[7]);

#endif
