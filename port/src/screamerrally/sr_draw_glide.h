#ifndef OS_RALLY_GLIDE_H
#define OS_RALLY_GLIDE_H
#include <stddef.h>
#include <stdint.h>
#include "common/glide/glide_gpu.h"
/* Rally texture conversion, independent of the graphics context (sizes, state and fog: common/glide/glide_material.h). */
typedef os_glide_texture_info sr_glide_texture_info;
int sr_glide_texture(sr_glide_texture_info *,uint32_t *,size_t,const uint8_t *,size_t,const uint16_t[256],unsigned type,unsigned,unsigned,float quality,const uint32_t *blend_to);
#endif
