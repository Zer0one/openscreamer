/* Reference fixture only: linked into a private host, never the app.
 * The decoder test enumerates all u16 texels through original GOG routines. */
#include "dinput.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void dump(const char *name,unsigned base,size_t n){
 const char *root=getenv("S4X4_BINDING_DUMP");if(!root||!base||n>16777216)return;
 char path[1024];snprintf(path,sizeof path,"%s/%s",root,name);FILE *f=fopen(path,"wb");if(f){fwrite(hle_ptr(base),1,n,f);fclose(f);}
}
void qa_binding_dump(unsigned v){
 static int done;if(done++)return;
 unsigned body=v+0xdb8;
 fprintf(stderr,"BIND vehicle=%x body=%x vp=%x fp=%x counts=%u,%u base=%u\n",v,body,MEM32(body+4),MEM32(body+8),MEM32(body+0xc),MEM32(body+0x14),MEM32(v+0x97f88-8*QA_CD));
 dump("body.vertices",MEM32(body+4),MEM32(body+0xc)*52);
 dump("body.faces",MEM32(body+8),MEM32(body+0x14)*48);
 dump("vehicle.header",v,0x12000);
 dump("body.transform",v+0xc0fe8-8*QA_CD,56);
 dump("texture.base",v+0x97f88-8*QA_CD,4);
}

#ifndef QA_CD
#error Build this fixture with an explicit QA_CD edition flag
#endif

#if !QA_CD
int s4x4_check_music(void){
 mach_enter();
 uint32_t src=hle_va(hle_alloc(131072)),dst=hle_va(hle_alloc(262144)),size=131072;
 for(unsigned i=0;i<65536;i++)MEM16(src+i*2)=i;
 const unsigned addresses[]={0x4036a0,0x403770,0x403840};
 const char *names[]={"original-8.rgba","original-10.rgb","original-11.rgba"};
 MEM8(0x4f307b)=0;
 for(unsigned n=0;n<3;n++){
  g_ecx=src;g_edx=dst;hle_call_guest(addresses[n],1,&size);
  char path[1024];snprintf(path,sizeof path,"%s/%s",getenv("S4X4_BINDING_DUMP"),names[n]);
  FILE*f=fopen(path,"wb");if(!f)return 1;fwrite(hle_ptr(dst),1,65536*(n==1?3:4),f);fclose(f);
 }
 puts("original texel decoder enumeration complete");mach_leave();return 0;
}

#endif
