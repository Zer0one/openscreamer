#ifndef OS_GLIDE_MATERIAL_H
#define OS_GLIDE_MATERIAL_H
#include <stddef.h>
#include <stdint.h>
#include "common/glide/glide_gpu.h"
/* Texture size, resampling, material state and fog table: the same in Screamer 2's 3Dfx program and
 * in Rally's (glide_material.c), independent of the graphics context. */
int glide_dimensions(unsigned,unsigned,float quality,unsigned *,unsigned *);
int glide_resample(uint8_t *,size_t,const uint8_t *,size_t,unsigned,unsigned,unsigned,unsigned,unsigned stride);
int glide_material_state(os_glide_state *,unsigned type,int glow,uint32_t key);
int glide_fog_table(uint8_t[64],int distance,int fog_colour_nonzero);
static inline uint32_t glide_rgb444(unsigned c)
{return 0xff000000u|((c>>8&15)*17)<<16|((c>>4&15)*17)<<8|(c&15)*17;}
static inline unsigned glide_pack444(uint32_t c)
{return (c>>12&0xf00)|(c>>8&0xf0)|(c>>4&15);}
static inline uint32_t glide_palette_rgb(uint16_t c)
{return 0xff000000u|(uint32_t)(c>>11)<<19|(uint32_t)(c>>5&63)<<10|(c&31)<<3;}
#endif
