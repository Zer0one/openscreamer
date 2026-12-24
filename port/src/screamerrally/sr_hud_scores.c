#include <stdio.h>

#include "common/picture.h"
#include "common/text.h"
#include "screamer2/s2_hud.h"
#include "screamerrally/sr_hud.h"
#include "screamerrally/sr_hud_champ_result.h"
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_hud_scores.h"
#include "screamerrally/sr_menu_text.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_save_choice.h"

void rally_solo_score_board(const rally_choice_disk *scores,int group,int rank,int circuit,
                                      int arcade,int choices,int choice,unsigned blink_ticks,float timer,float elapsed,
                                      rally_score_scroll_state *state)
{
    s2_sprite_centred(4,35+circuit);
    rally_hud_shade(0,180,320,20);
    int width=320/choices;
    for(int option=0;option<choices;option++){
        int blink=option==choice && (blink_ticks&32);
        int font=blink?8:7;
        const char *s=rally_game_text[16-choices+option];
        s2_text(option*width+((width-s2_text_wide(s,font,2))>>1),184,s,font,blink?3:1,2);
    }
    /* Time Attack passes physical x=30 even in high resolution. Arcade scales x. */
    rally_hud_shade(arcade?30:30/g_s,78,260,64);
    int y=(int)(80.-12.*state->scroll);
    for(int i=state->first;i<state->first+6 && i<RALLY_SCORE_SLOTS;i++,y+=12){
        rally_score_row row;
        if(!rally_score_read(scores,group,i,&row))continue;
        char time[24],line[68];rally_format_race_time(time,sizeof time,row.time);
        snprintf(line,sizeof line,"\1%s%d. %s      %s",i<9?" ":"",i+1,row.name,time);
        rally_result_clip(81,140);
        s2_text(50,y,line,i==rank?8:7,i==rank?3:1,2);
        rally_result_clip(80,140);
        if(row.team<4 && row.model<5)hud_sprite_draw(134,y-1,42+(int)row.team*5+(int)row.model);
    }
    rally_result_clip(0,200);
    int target=rank-2;
    if(state->first<target && timer>=4.5f){
        state->scroll+=elapsed*4.f;
        if(state->scroll>1.f){state->scroll=0;state->first++;}
    }
}

void rally_champ_score_board(const rally_champ_standings *table,int saved,int circuit,
                                   int replay,int choice,unsigned ticks)
{
    static const int points[]={0,10,6,3,1,0,0};
    s2_sprite_centred(4,35+circuit);
    rally_hud_shade(0,180,320,20);
    for(int i=0;i<=replay;i++){
        int highlight=i==choice && (ticks&32);
        int font=highlight?8:7,width=replay?160:320;
        const char *label=rally_game_text[replay && !i?13:17];
        s2_text(i*width+((width-s2_text_wide(label,font,2))>>1),184,label,font,highlight?3:1,2);
    }
    int rows=0;
    for(int i=0;i<table->count;i++)if(saved || table->drivers[i].finished)rows++;
    int y=85-5*(rows-1);
    rally_hud_shade(6,y-2,312,saved?13*rows+14:12*rows+20);
    s2_text(38,y,rally_game_text[18],7,1,2);
    for(int i=0;i<table->count;i++){
        const rally_champ_driver *d=&table->drivers[i];
        if(!saved && !d->finished)continue;
        char time[24],line[80];int award=points[d->rank];
        rally_format_race_time(time,sizeof time,d->time);
        snprintf(line,sizeof line,"\1%d. %s        %s %s%d",d->rank,d->name,time,award<10?" ":"",award);
        int top=y+17+12*(d->rank-1);
        s2_text(38,top,line,7,1,2);
        hud_sprite_draw(113,top-1,42+d->team*5+d->model);
    }
}
