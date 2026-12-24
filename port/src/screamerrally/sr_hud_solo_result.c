#include <stdio.h>

#include "screamer2/s2_hud.h"
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_hud_solo_result.h"
#include "screamerrally/sr_menu_text.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_laps.h"

/* First four seconds of the solo result. STARTL 0x3b6dd, 0x3bea9, 0x3c6dd. */
void rally_solo_finish_opening(const rally_session *session,float timer,unsigned flags)
{
    if(timer>=4.f || (flags&8))return;
    const rally_race_car *driver=&session->timing[0];
    char text[96];
    switch(session->mode&7){
    case 1:
    case 2:{
        int place=session->place[0];
        if(place==1)s2_text_centred(70,rally_game_text[7],0,1,2);
        snprintf(text,sizeof text,"%s %s",rally_game_text[place-1],rally_game_text[6]);
        s2_text_centred(100,text,0,1,2);
        rally_format_race_time(text,sizeof text,driver->race_time);
        s2_text_centred(130,text,0,1,2);
        break;
    }
    case 4:
        s2_text_centred(60,rally_game_text[23],0,1,2);
        rally_format_race_time(text,sizeof text,driver->race_time);
        s2_text_centred(80,text,0,1,2);
        s2_text_centred(100,rally_game_text[40],0,1,2);
        rally_format_race_time(text,sizeof text,driver->best_lap);
        s2_text_centred(120,text,0,1,2);
        break;
    }
}
