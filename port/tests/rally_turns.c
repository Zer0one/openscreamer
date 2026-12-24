/* The generated Rally turn table: every value, by checksum, and the distance of
 * each sample from the truncation boundary where another libm could change it. */
#include "screamerrally/sr_draw_transform.h"
#include <stdio.h>

int main(void)
{
    uint32_t sum=2166136261u;            /* FNV-1a, little-endian sine/cosine pairs */
    double nearest=1;
    for(int i=0;i<2048;i++)for(int k=0;k<2;k++){
        const unsigned word=(uint16_t)rally_turn_table[i][k];
        sum=(sum^(word&255))*16777619u;
        sum=(sum^(word>>8))*16777619u;
        const double angle=i*3.141592/1024.0,value=(k?cos(angle):sin(angle))*32768.0;
        const double gap=fabs(value-nearbyint(value));
        if((i || k) && fabs(value)<32767.0 && gap<nearest)nearest=gap;
    }
    printf("rally turns: sum 0x%08x, nearest boundary %.9f\n",(unsigned)sum,nearest);
    return sum!=0x386a9ad9u || nearest<0.0001;
}
