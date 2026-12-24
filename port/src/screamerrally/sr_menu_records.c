#include <stdio.h>

#include "common/picture.h"
#include "common/text.h"
#include "screamer2/s2_hud.h"
#include "screamerrally/sr_hud.h"
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_menu.h"
#include "screamerrally/sr_menu_records.h"
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_menu_text.h"
#include "screamerrally/sr_save_choice.h"
#include "screamerrally/sr_save_host.h"

void sr_records_load(sr_record_page *page,const sr_choice_disk *disk)
{
    static const unsigned limits[]={2,3,4,7};
    *page=(sr_record_page){0};
    for(int i=0;i<4;i++){
        unsigned value=sr_ui_get32(disk->data+0x58+4*i);
        page->filter[i]=value<limits[i]?(int)value:0;
    }
    if(page->filter[1]==2)page->filter[2]=1;
}
unsigned sr_records_event(sr_record_page *p,int event,int stadium,const sr_choice_disk *disk)
{
    const int limits[]={2,3,4,stadium?7:6};
    switch(event){
    case 1:if(p->row>0)p->row--;break;
    case 2:if(p->row<14)p->row++;break;
    case 4:if(p->field>0)p->field--;break;
    case 8:if(p->field<4)p->field++;break;
    case 16:
        if(p->field==4){
            int mode=p->filter[1]==0?1:p->filter[1]==1?0:2;
            int group=sr_score_group(mode,sr_track_order[p->filter[3]],p->filter[2],p->filter[0]);
            sr_score_row score;
            return sr_score_read(disk,group,p->row,&score)?score.replay:0;
        }
        if(p->field!=2 || (!p->filter[0] && p->filter[1]<2))
            p->filter[p->field]=(p->filter[p->field]+1)%limits[p->field];
        break;
    }
    if(p->filter[1]==2)p->filter[2]=1;
    return 0;
}
static int sr_menu_line(int y){return g_rally_glide_hud?sr_glide_hud_y(y*g_s):y*g_s;}
void sr_records_draw(const sr_record_page *p,const sr_choice_disk *scores,unsigned ticks)
{
    int circuit=sr_track_order[p->filter[3]];
    int label[]={142+p->filter[0],144+p->filter[1],147+p->filter[2],151+circuit,158};
    s2_sprite_centred(2,11);
    for(int i=0;i<5;i++){
        int lit=i==p->field && (ticks&32),font=lit?3:2;
        int width=i==4?320:160,area=i==1 || i==3?160:0;
        const char *text=sr_strings[label[i]];
        s2_text(area+((width-s2_text_wide(text,font,2))>>1),44+(i/2)*21-(i==4),text,font,lit?3:1,2);
    }
    int category=p->filter[1]==0?1:p->filter[1]==1?0:2;
    int group=sr_score_group(category,circuit,p->filter[2],p->filter[0]);
    int first=p->row<3?0:p->row>=12?10:p->row-2;
    unsigned replay=0;
    for(int i=first;i<first+6 && i<15;i++){
        sr_score_row score;
        if(!sr_score_read(scores,group,i,&score))continue;
        int selected=i==p->row,top=122+12*(i-first);
        if(selected)replay=score.replay;
        char time[24],line[72];sr_format_race_time(time,sizeof time,score.time);
        snprintf(line,sizeof line,"\1%s%d. %s      %s",i<9?" ":"",i+1,score.name,time);
        g_clip[2]=sr_menu_line(121);g_clip[3]=sr_menu_line(180);
        s2_text(50,top,line,selected?3:2,selected?3:1,2);
        g_clip[2]=sr_menu_line(119);
        if(score.team<4 && score.model<5)hud_sprite_draw(134,top-1,131+5*score.team+score.model);
    }
    g_clip[2]=0;g_clip[3]=FB_H;
    if(!replay)for(int i=0;i<3;i++)sr_hud_shade(33,81,258,18);
}
