/*
 * glide_material.c - what the two 3Dfx programs do alike with a material: a texture's size on the
 * card and its resampling, the Glide state of a material, the fog table.
 *
 * Shared by proof (docs/ENGINE_ARCHITECTURE.md, rule 4): the same inputs through Screamer 2's 3Dfx
 * program and through Rally's give the same sizes, formats and glow (texture conversion S2 0xce542,
 * Rally 0xccae2), the same Glide calls (S2 0xcdde8, Rally 0xcc388) and the same fog tables
 * (S2 0x56ca6, Rally 0x5527a); the developer's tools/verify_rally_glide.py --s2-image runs both.
 * What differs stays in each game's file: the colour a texture is keyed by (s2_draw_glide.c,
 * sr_draw_glide.c).
 */
#include "common/glide/glide_material.h"
#include "common/maths.h"
#include <string.h>

static unsigned glide_dimension(unsigned value)
{return value<6?4:value<12?8:value<26?16:value<56?32:value<112?64:value<224?128:256;}
int glide_dimensions(unsigned u,unsigned v,float quality,unsigned *w,unsigned *h)
{
 if(!w || !h || !u || u>256 || !v || v>256 || !isfinite(quality) || quality<=0 || quality>1)return 0;
 unsigned x=glide_dimension((unsigned)((double)u*quality)),y=glide_dimension((unsigned)((double)v*quality));
 if(x<y){if(y/x>15)y>>=1;}else if(x/y>15)x>>=1;
 *w=x;*h=y;return 1;
}
/* The resampler (Rally 0xdb470) uses 16-bit fractional carry, advancing before each upsampled
 * fetch. A downsample can emit one extra column/row; the next row overwrites
 * it in the original. Only the actual destination rectangle is exposed here. */
static int glide_sample_axis(unsigned *map,unsigned source,unsigned destination)
{
 unsigned low=source<destination?source:destination,high=source>destination?source:destination;
 if(source!=destination)low+=source>destination?1:-1;
 uint32_t increment=(uint32_t)(((uint64_t)low<<16)/high)<<16,phase=0;unsigned used=0,at=0;
 if(source<destination) {
  for(unsigned i=0;i<destination;i++){uint32_t previous=phase;phase+=increment;if(phase<previous)at++;if(at>=source)return 0;map[i]=at;}
 } else for(unsigned i=0;i<source && used<destination;i++) {
  uint32_t previous=phase;phase+=increment;if(!increment || phase<previous)map[used++]=i;
 }
 return source<destination || used==destination;
}
int glide_resample(uint8_t*out,size_t capacity,const uint8_t*source,size_t bytes,unsigned u,unsigned v,unsigned w,unsigned h,unsigned stride)
{
 if(!out || !source || !u || u>256 || !v || v>256 || !w || w>256 || !h || h>256 || stride<u || capacity<(size_t)w*h || bytes<(size_t)(v-1)*stride+u)return 0;
 unsigned x[256],y[256];if(!glide_sample_axis(x,u,w) || !glide_sample_axis(y,v,h))return 0;
 for(unsigned j=0;j<h;j++)for(unsigned i=0;i<w;i++)out[(size_t)j*w+i]=source[(size_t)y[j]*stride+x[i]];
 return 1;
}
int glide_material_state(os_glide_state*s,unsigned type,int glow,uint32_t key)
{
 if(!s)return 0;
 s->p[GS_DEPTH_MODE]=s->p[GS_DEPTH_WRITE]=0;
 s->p[GS_COLOR_FUNC]=3;s->p[GS_COLOR_FACTOR]=8;s->p[GS_COLOR_LOCAL]=1;s->p[GS_COLOR_OTHER]=type==128?2:1;
 s->p[GS_ALPHA_SOURCE]=2;s->p[GS_KEY_MODE]=type==64 || type==224?1:0;s->p[GS_KEY_COLOR]=key;
 s->p[GS_SRC_RGB]=4;s->p[GS_DST_RGB]=0;s->p[GS_SRC_ALPHA]=4;s->p[GS_DST_ALPHA]=0;
 s->p[GS_CLAMP_S]=s->p[GS_CLAMP_T]=type!=160;
 s->p[GS_MIN_FILTER]=s->p[GS_MAG_FILTER]=1;s->p[GS_TEX_FUNC]=1;
 if(type==224)s->p[GS_DST_RGB]=2;
 if(type==256 || type==288){s->p[GS_SRC_RGB]=1;s->p[GS_DST_RGB]=5;}
 if(type==288 && glow){s->p[GS_SRC_RGB]=s->p[GS_DST_RGB]=2;s->p[GS_FOG_MODE]=0;}
 return 1;
}
int glide_fog_table(uint8_t table[64],int distance,int coloured)
{
 if(!table || distance>=0 || distance< -10000000)return 0;
 float reach=(float)(coloured?distance:distance+distance/2);uint8_t result[64]={0};
 for(int i=3;i<32;i++) {
  float at=(float)((i-3)*-800);if(at<reach)at=(float)((double)reach-1.);
  result[32+i]=(uint8_t)(int)(sin(((double)at/reach)*1.570796327)*255.);
 }
 memcpy(table,result,sizeof result);return 1;
}
