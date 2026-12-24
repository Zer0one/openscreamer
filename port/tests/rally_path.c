#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "screamerrally/sr_world_path.h"
static void word(unsigned char*p,int32_t v){uint32_t u=(uint32_t)v;for(int i=0;i<4;i++)p[i]=(unsigned char)(u>>(8*i));}
int main(void)
{
 unsigned char bytes[120]={0};word(bytes,2);word(bytes+8+16,1);
 word(bytes+8+20,0);word(bytes+8+32,100);word(bytes+64+20,200);word(bytes+64+32,300);
 rally_path p,old;assert(rally_path_read(bytes,sizeof bytes,&p));old=p;
 float out[3];assert(rally_path_sample(&p,0,0,0,out));assert(out[0]==50);
 assert(rally_path_sample(&p,0,0,1,out));assert(out[0]==150);
 assert(rally_path_sample(&p,0,1,0,out));assert(out[0]==150);
 assert(!rally_path_read(bytes,sizeof bytes-1,&p));assert(!memcmp(&p,&old,sizeof p));
 word(bytes+8+16,0);assert(!rally_path_read(bytes,sizeof bytes,&p));word(bytes+8+16,1);
 float frozen[3]={17,18,19};memcpy(out,frozen,sizeof out);
 assert(!rally_path_sample(&p,0,0,NAN,out));assert(!memcmp(out,frozen,sizeof out));
 assert(!rally_path_sample(&p,2,0,0,out));assert(!rally_path_sample(&p,0,2,0,out));
 return 0;
}
