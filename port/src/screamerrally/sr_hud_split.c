#include <stdio.h>

#include "common/picture.h"
#include "common/text.h"
#include "screamer2/s2_hud.h"
#include "screamerrally/sr_hud_split.h"

/* STARTL 0x3a538..0x3a6f2, lap and position in each Battle viewport. */
void rally_battle_standing(int player,int completed,int target,int place,unsigned flags)
{
    if (flags & 1) return;
    char number[32];
    int y = player * 100 * g_s;
    int lap = completed < target ? completed + 1 : target;
    int spacing = 2 * g_s;
    g_hud_native = 1;
    snprintf(number,sizeof number,"%d:",lap);
    int width = s2_text(8*g_s,y+7*g_s,number,1,1,spacing);
    snprintf(number,sizeof number,"%d",target);
    s2_text(width+5*g_s,y+16*g_s,number,4,1,spacing);
    if (place == 1) hud_sprite_px(270*g_s,y,51);
    snprintf(number,sizeof number,"%d",place);
    s2_text(286*g_s,y+7*g_s,number,1,1,spacing);
    g_hud_native = 0;
}

/* STARTL 0x3a350. Distance is the signed along-track distance in world units.
 * Keep the float store before the limits and convert after resolution scaling. */
int rally_battle_marker_x(float self,float other,int scale)
{
    float gap=(float)(((double)self-other)*.000005);
    if(gap>1.f)gap=1.f;
    if(gap< -1.f)gap=-1.f;
    return (int)((156.-(double)gap*50.)*scale);
}
