#ifndef OS_RALLY_GLIDE_H
#define OS_RALLY_GLIDE_H
#include <stddef.h>
#include <stdint.h>
#include "common/glide/glide_gpu.h"
/* Rally texture conversion and material state, independent of the graphics context. */
typedef os_glide_texture_info sr_glide_texture_info;
int sr_glide_dimensions(unsigned,unsigned,float quality,unsigned *,unsigned *);
int sr_glide_resample(uint8_t *,size_t,const uint8_t *,size_t,unsigned,unsigned,unsigned,unsigned,unsigned stride);
int sr_glide_texture(sr_glide_texture_info *,uint32_t *,size_t,const uint8_t *,size_t,const uint16_t[256],unsigned type,unsigned,unsigned,float quality,const uint32_t *blend_to);
int sr_glide_material_state(os_glide_state *,unsigned type,int glow,uint32_t key);
int sr_glide_fog_table(uint8_t[64],int distance,int fog_colour_nonzero);
#endif
