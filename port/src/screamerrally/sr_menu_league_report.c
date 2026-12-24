#include <stdio.h>

#include "screamer2/s2_hud.h"
#include "screamerrally/sr_menu.h"
#include "screamerrally/sr_menu_league_report.h"
#include "screamerrally/sr_menu_text.h"

/* STARTL 0x38f67 builds the standings in entrant order. The signed-long
 * descending sort at 0x2d444 leaves equal point totals in that order. */
void rally_league_report(const int points[6],const char *player,int round,int rounds,unsigned ticks)
{
    int order[6]={0,1,2,3,4,5};
    for(int i=1;i<6;i++){
        int entrant=order[i],j=i;
        while(j && points[order[j-1]]<points[entrant]){
            order[j]=order[j-1];j--;
        }
        order[j]=entrant;
    }
    s2_sprite_centred(2,12);
    char line[72];
    for(int i=0;i<6;i++){
        int entrant=order[i],score=points[entrant];
        char cpu[4]={'C','P',(char)('0'+entrant),0};
        snprintf(line,sizeof line,"\1%d. %.3s %s%d",i+1,entrant?cpu:player,score<10?" ":"",score);
        s2_text_centred(38+18*i,line,1,1,2);
    }
    if(round<rounds){
        snprintf(line,sizeof line,"%s %d",rally_strings[159],round);
        s2_text_centred(152,line,2,1,2);
        snprintf(line,sizeof line,"%s %d",rally_strings[160],rounds-round);
        s2_text_centred(164,line,2,1,2);
    }
    if((ticks&127)<64)s2_text_centred(188,rally_strings[15],2,1,2);
}
