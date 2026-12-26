#include "screamerrally/sr_draw_glide.h"
#include "common/glide/glide_material.h"
#include "engine/render_format.h"

int sr_glide_texture(sr_glide_texture_info*info,uint32_t*out,size_t capacity,const uint8_t*source,size_t bytes,const uint16_t palette[256],unsigned type,unsigned u,unsigned v,float quality,const uint32_t*blend)
{
 if(!info || !out || !palette || (type==288 && !blend))return 0;
 unsigned w,h;if(!glide_dimensions(u,v,quality,&w,&h) || capacity<(size_t)w*h)return 0;
 uint8_t indices[256*256];if(!glide_resample(indices,sizeof indices,source,bytes,u,v,w,h,256))return 0;
 uint16_t key=palette[0];
 sr_glide_texture_info result={w,h,(type==16 || type==64) && w*h>1024?5:10,0,os_rgb565(key)&0xffffffu};
 /* The original RGB565 -> chroma-key helper has this one table anomaly. */
 if((key>>5&63)==40)result.key=(result.key&~0xff00u)|0xab00u;
 if(type==256 || type==288)result.format=12;
 if(type==288)for(unsigned i=0;i<w*h;i++)if(indices[i]>=48 && indices[i]<64){result.glow=1;result.format=10;break;}
 for(unsigned i=0;i<w*h;i++) {
  unsigned index=indices[i],c=palette[index];uint32_t pixel;
  if(type==256) {
   unsigned word=(c>>12&15)<<8|(c>>7&15)<<4|(c>>1&15);
   pixel=index?(glide_rgb444(word)&0xffffffu)|(index<240?255u:102u)<<24:0;
  } else if(type==288) {
   if(result.glow){unsigned n=(index&15)+17;if(n>31)n=31;pixel=os_rgb565((uint16_t)(n<<11|n<<6|n));}
   else if(!index)pixel=0;
   else if(index<96) {
    uint32_t colour=index<48?blend[(index/16)*16+1]:0xffffffffu;
    pixel=(glide_rgb444(glide_pack444(colour))&0xffffffu)|((index&15)*17)<<24;
   } else pixel=glide_rgb444((c>>12&15)<<8|((((c>>5&63)+1)>>2)>15?15:((c>>5&63)+1)>>2)<<4|(c>>1&15));
  } else pixel=result.format==5?glide_palette_rgb((uint16_t)c):os_rgb565((uint16_t)c);
  if(type==64 && result.format==5 && !index)pixel=0xff000000u|result.key;
  out[i]=pixel;
 }
 *info=result;return 1;
}
