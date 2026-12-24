#include <stdio.h>

#include "screamer2/s2_hud.h"
#include "screamerrally/sr_hud.h"
#include "screamerrally/sr_hud_battle_result.h"
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_menu_text.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_laps.h"

/* STARTL 0x3b555..0x3b5e9. The menu-input service supplies key edges. */
int rally_battle_result_event(int *choice,unsigned event)
{
    if(event==4)*choice=0;
    if(event==8)*choice=1;
    return event==16 ? (*choice ? 3 : 1) : 0;
}

/* STARTL 0x3b434. A driver's result is visible as soon as that driver
 * finishes. Only the two local finish flags enable the shared choice. */
void rally_battle_results(const rally_session *s,int choice,unsigned blink)
{
    for(int player=0;player<2;player++){
        if(!(s->timing[player].flags&1))continue;
        int rank=s->place[player];
        char text[96];
        snprintf(text,sizeof text,"%s %s",rally_game_text[rank-1],rally_game_text[6]);
        s2_text_centred(40+100*player,text,0,1,2);
        rally_format_race_time(text,sizeof text,s->timing[player].race_time);
        s2_text_centred(58+100*player,text,0,1,2);
    }
    if(!(s->timing[0].flags&s->timing[1].flags&1))return;
    rally_hud_shade(0,180,320,20);
    for(int option=0;option<2;option++){
        int highlight=option==choice && (blink&32);
        const char *label=rally_game_text[14+option];
        int font=highlight?8:7;
        int x=160*option+((160-s2_text_wide(label,font,2))>>1);
        s2_text(x,184,label,font,highlight?3:1,2);
    }
}
