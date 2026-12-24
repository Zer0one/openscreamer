#include "screamer2/s2_draw_glide.h"
#include "engine/render_format.h"
#include "common/maths.h"
#include <string.h>

static unsigned s2_dimension(unsigned value)
{return value<6?4:value<12?8:value<26?16:value<56?32:value<112?64:value<224?128:256;}
static int s2_glide_dimensions(unsigned u,unsigned v,float quality,unsigned *w,unsigned *h)
{
 if(!w || !h || !u || u>256 || !v || v>256 || !isfinite(quality) || quality<=0 || quality>1)return 0;
 unsigned x=s2_dimension((unsigned)((double)u*quality)),y=s2_dimension((unsigned)((double)v*quality));
 if(x<y){if(y/x>15)y>>=1;}else if(x/y>15)x>>=1;
 *w=x;*h=y;return 1;
}
/* The texture resampler uses 16-bit fractional carry, advancing before each upsampled
 * fetch. A downsample can emit one extra column/row; the next row overwrites
 * it in the original. Only the actual destination rectangle is exposed here. */
static int s2_sample_axis(unsigned *map,unsigned source,unsigned destination)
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
static int s2_glide_resample(uint8_t*out,size_t capacity,const uint8_t*source,size_t bytes,unsigned u,unsigned v,unsigned w,unsigned h,unsigned stride)
{
 if(!out || !source || !u || u>256 || !v || v>256 || !w || w>256 || !h || h>256 || stride<u || capacity<(size_t)w*h || bytes<(size_t)(v-1)*stride+u)return 0;
 unsigned x[256],y[256];if(!s2_sample_axis(x,u,w) || !s2_sample_axis(y,v,h))return 0;
 for(unsigned j=0;j<h;j++)for(unsigned i=0;i<w;i++)out[(size_t)j*w+i]=source[(size_t)y[j]*stride+x[i]];
 return 1;
}
static uint32_t s2_rgb444(unsigned c)
{return 0xff000000u|((c>>8&15)*17)<<16|((c>>4&15)*17)<<8|(c&15)*17;}
static unsigned s2_pack444(uint32_t c)
{return (c>>12&0xf00)|(c>>8&0xf0)|(c>>4&15);}
static uint32_t s2_palette_rgb(uint16_t c)
{return 0xff000000u|(uint32_t)(c>>11)<<19|(uint32_t)(c>>5&63)<<10|(c&31)<<3;}
/* S2 0xcec59 samples the middle of the resized texture. The red
 * contribution is zero after its shift and mask at 0xced69. */
static uint16_t s2_texture_key(const uint8_t *indices,unsigned w,unsigned h,const uint16_t *palette)
{
    unsigned size=w*h,green=0,blue=0,count=0;
    unsigned end=size/2+size/4+w;
    for(unsigned i=size/2;i<end && i<size;i++) {
        unsigned index=indices[i];
        if(!index)continue;
        unsigned c=palette[index];
        green+=(c>>5)&63;blue+=c&31;count++;
    }
    unsigned average=count?((green/count)<<5)|(blue/count):0;
    for(int direction=1;direction>=-1;direction-=2) {
        for(int step=1;step<=4;step++) {
            int candidate=(int)average+direction*step;
            if(candidate<1 || candidate>65535)break;
            unsigned index=1;
            while(index<256 && palette[index]!=candidate)index++;
            if(index==256)return (uint16_t)candidate;
        }
    }
    return 0xff00;
}

int s2_glide_bank_key(uint16_t *key,const uint8_t *source,size_t bytes,
                      const uint16_t palette[256],unsigned u,unsigned v)
{
    unsigned w,h;
    uint8_t indices[256*256];
    if(!key || !palette || !s2_glide_dimensions(u,v,1.f,&w,&h) ||
       !s2_glide_resample(indices,sizeof indices,source,bytes,u,v,w,h,256))return 0;
    *key=s2_texture_key(indices,w,h,palette);
    return 1;
}
int s2_glide_texture(uint16_t bank_key,s2_glide_texture_info*info,uint32_t*out,size_t capacity,const uint8_t*source,size_t bytes,const uint16_t palette[256],unsigned type,unsigned u,unsigned v,float quality,const uint32_t*blend)
{
 if(!info || !out || !palette || (type==288 && !blend))return 0;
 unsigned w,h;if(!s2_glide_dimensions(u,v,quality,&w,&h) || capacity<(size_t)w*h)return 0;
 uint8_t indices[256*256];if(!s2_glide_resample(indices,sizeof indices,source,bytes,u,v,w,h,256))return 0;
 uint16_t key=type==16?bank_key:s2_texture_key(indices,w,h,palette);
 s2_glide_texture_info result={w,h,(type==16 || type==64) && w*h>1024?5:10,0,os_rgb565(key)&0xffffffu};
 /* The original RGB565 -> chroma-key helper has this one table anomaly. */
 if((key>>5&63)==40)result.key=(result.key&~0xff00u)|0xab00u;
 if(type==256 || type==288)result.format=12;
 if(type==288)for(unsigned i=0;i<w*h;i++)if(indices[i]>=48 && indices[i]<64){result.glow=1;result.format=10;break;}
 for(unsigned i=0;i<w*h;i++) {
  unsigned index=indices[i],c=palette[index];uint32_t pixel;
  if(!index && result.format==10 && (type==16 || type==64 || type==224))c=key;
  if(type==256) {
   unsigned word=(c>>12&15)<<8|(c>>7&15)<<4|(c>>1&15);
   pixel=index?(s2_rgb444(word)&0xffffffu)|(index<240?255u:102u)<<24:0;
  } else if(type==288) {
   if(result.glow){unsigned n=(index&15)+17;if(n>31)n=31;pixel=os_rgb565((uint16_t)(n<<11|n<<6|n));}
   else if(!index)pixel=0;
   else if(index<96) {
    uint32_t colour=index<48?blend[(index/16)*16+1]:0xffffffffu;
    pixel=(s2_rgb444(s2_pack444(colour))&0xffffffu)|((index&15)*17)<<24;
   } else pixel=s2_rgb444((c>>12&15)<<8|((((c>>5&63)+1)>>2)>15?15:((c>>5&63)+1)>>2)<<4|(c>>1&15));
  } else pixel=result.format==5?s2_palette_rgb((uint16_t)c):os_rgb565((uint16_t)c);
  if(type==64 && result.format==5 && !index)pixel=0xff000000u|result.key;
  out[i]=pixel;
 }
 *info=result;return 1;
}
int s2_glide_material_state(os_glide_state*s,unsigned type,int glow,uint32_t key)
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
int s2_glide_fog_table(uint8_t table[64],int distance,int coloured)
{
 if(!table || distance>=0 || distance< -10000000)return 0;
 float reach=(float)(coloured?distance:distance+distance/2);uint8_t result[64]={0};
 for(int i=3;i<32;i++) {
  float at=(float)((i-3)*-800);if(at<reach)at=(float)((double)reach-1.);
  result[32+i]=(uint8_t)(int)(sin(((double)at/reach)*1.570796327)*255.);
 }
 memcpy(table,result,sizeof result);return 1;
}
