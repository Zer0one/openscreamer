/* SR STARTL 0x2a51c, 0x2a8e4 and the row insertion in 0x2ce80. */
#include "screamerrally/sr_save_choice.h"
#include <math.h>
#include <string.h>

enum { SCORES_OFFSET=0x9f4, TOTAL_GROUPS=3*7*4, GROUPS=TOTAL_GROUPS+3*7,
       COLUMN_BYTES=4*RALLY_SCORE_SLOTS, GROUP_BYTES=COLUMN_BYTES*5 };
_Static_assert(SCORES_OFFSET+GROUPS*GROUP_BYTES<=RALLY_CHOICE_DISK_BYTES,"Rally score layout");

static uint32_t load32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static void store32(unsigned char *p,uint32_t v)
{
    p[0]=(unsigned char)v;p[1]=(unsigned char)(v>>8);
    p[2]=(unsigned char)(v>>16);p[3]=(unsigned char)(v>>24);
}

void rally_choice_disk_decode(rally_choice_disk *disk,const unsigned char *file)
{
    for(uint32_t i=0;i<RALLY_CHOICE_DISK_BYTES/4;i++)
        store32(disk->data+i*4,(load32(file+i*4)^i)-i*(0x104f1u+0x1bu));
}

void rally_choice_disk_encode(const rally_choice_disk *disk,unsigned char *file)
{
    for(uint32_t i=0;i<RALLY_CHOICE_DISK_BYTES/4;i++)
        store32(file+i*4,(load32(disk->data+i*4)+i*(0x104f1u+0x1bu))^i);
}

void rally_choice_disk_init(rally_choice_disk *disk)
{
    unsigned char *data=disk->data;
    /* The original passes a zero byte count to its fill service. Fields
     * outside the explicit writes retain their previous contents. */
    memcpy(data+4,"MIL",4);memcpy(data+8,"MIL",4);
    const struct { unsigned offset,value; } prefs[]={
        {0x3c,2},{0x40,1},{0x44,1},{0x60,1},{0x6c,0x7fff},
        {0x70,0x7fff},{0x74,0x5fff},{0x78,2}
    };
    for(unsigned i=0;i<sizeof prefs/sizeof prefs[0];i++)
        store32(data+prefs[i].offset,prefs[i].value);
    for(int team=0;team<4;team++){
        store32(data+0xc4+team*0x188,0);
        for(int slot=0;slot<16;slot++){
            unsigned char *setup=data+0xcc+team*0x188+slot*0x18;
            for(int field=0;field<6;field++)
                store32(setup+field*4,field==2?0:2);
        }
    }
    for(int group=0;group<GROUPS;group++)
        for(int row=0;row<RALLY_SCORE_SLOTS;row++){
            unsigned char *p=data+SCORES_OFFSET+group*GROUP_BYTES+row*4;
            store32(p,0x4560fffc);
            memcpy(p+COLUMN_BYTES,"MIL",4);
            store32(p+COLUMN_BYTES*2,0);
            store32(p+COLUMN_BYTES*3,0);
            store32(p+COLUMN_BYTES*4,row&3);
        }
}

int rally_score_length_group(int category,int circuit,int length_slot)
{
    if((unsigned)category>=3 || (unsigned)circuit>=7 || (unsigned)length_slot>=4)return -1;
    return (category*7+circuit)*4+length_slot;
}

int rally_score_group(int category,int circuit,int length_slot,int lap)
{
    int total=rally_score_length_group(category,circuit,length_slot);
    if(total<0)return -1;
    if(lap)return TOTAL_GROUPS+total/4;
    return category==2?total-length_slot+1:total;
}

int rally_score_read(const rally_choice_disk *disk,int group,int row,rally_score_row *out)
{
    if((unsigned)group>=GROUPS || (unsigned)row>=RALLY_SCORE_SLOTS)return 0;
    const unsigned char *p=disk->data+SCORES_OFFSET+group*GROUP_BYTES+row*4;
    uint32_t bits=load32(p);
    memcpy(&out->time,&bits,4);
    if(!isfinite(out->time) || out->time<0 || out->time>36000.f)return 0;
    memcpy(out->name,p+COLUMN_BYTES,3);out->name[3]=0;
    out->replay=load32(p+2*COLUMN_BYTES);
    out->team=load32(p+3*COLUMN_BYTES);
    out->model=load32(p+4*COLUMN_BYTES);
    return 1;
}

int rally_score_insert(rally_choice_disk *disk,int group,const rally_score_row *score)
{
    if((unsigned)group>=GROUPS || !isfinite(score->time) || score->time<0 ||
       score->name[3] || score->team>=4 || score->model>=5)return -1;
    unsigned char *table=disk->data+SCORES_OFFSET+group*GROUP_BYTES;
    int pos=0;
    for(;pos<RALLY_SCORE_SLOTS;pos++){
        uint32_t bits=load32(table+pos*4);
        float other;memcpy(&other,&bits,4);
        if(score->time<=other)break;
    }
    if(pos==RALLY_SCORE_SLOTS)return -1;
    unsigned char *p=table+pos*4;
    for(int col=0;col<5;col++){
        if(col==1){
            /* The original copies each driver's initials through the NUL. */
            for(int dest=RALLY_SCORE_SLOTS-1;dest>pos;dest--){
                unsigned char *source=table+COLUMN_BYTES+(dest-1)*4;
                size_t n=0;while(n<3 && source[n])n++;
                memcpy(source+4,source,n+1);
            }
        }else{
            memmove(p+col*COLUMN_BYTES+4,p+col*COLUMN_BYTES,4*(RALLY_SCORE_SLOTS-1-pos));
        }
    }
    uint32_t bits;memcpy(&bits,&score->time,4);
    store32(p,bits);
    memcpy(p+COLUMN_BYTES,score->name,strlen(score->name)+1);
    store32(p+2*COLUMN_BYTES,score->replay);
    store32(p+3*COLUMN_BYTES,score->team);
    store32(p+4*COLUMN_BYTES,score->model);
    return pos;
}

/* In 0x2ce80 the new row already occupies its place and the previous
 * last row has fallen off the table before the free ID search begins. */
unsigned rally_score_free_replay(const rally_choice_disk *disk,int group)
{
    if((unsigned)group>=TOTAL_GROUPS)return 0;
    const unsigned char *ids=disk->data+SCORES_OFFSET+group*GROUP_BYTES+2*COLUMN_BYTES;
    unsigned used=0;
    for(int row=0;row<RALLY_SCORE_SLOTS-1;row++){
        unsigned id=load32(ids+4*row);
        if(id<=RALLY_SCORE_SLOTS)used|=1u<<id;
    }
    for(unsigned id=1;id<=RALLY_SCORE_SLOTS;id++)if(!(used&(1u<<id)))return id;
    return 0;
}
