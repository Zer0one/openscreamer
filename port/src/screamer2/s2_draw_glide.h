#ifndef OS_S2_GLIDE_H
#define OS_S2_GLIDE_H
#include <stddef.h>
#include <stdint.h>
#include "common/glide/glide_gpu.h"
/* Screamer 2 texture conversion and material state, independent of the graphics context. */
typedef os_glide_texture_info s2_glide_texture_info;
int s2_glide_bank_key(uint16_t *,const uint8_t *,size_t,const uint16_t[256],unsigned,unsigned);
int s2_glide_texture(uint16_t bank_key,s2_glide_texture_info *,uint32_t *,size_t,const uint8_t *,size_t,const uint16_t[256],unsigned type,unsigned,unsigned,float quality,const uint32_t *blend_to);
int s2_glide_material_state(os_glide_state *,unsigned type,int glow,uint32_t key);
int s2_glide_fog_table(uint8_t[64],int distance,int fog_colour_nonzero);
#endif
