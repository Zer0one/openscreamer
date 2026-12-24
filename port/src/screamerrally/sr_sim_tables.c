#include "screamerrally/sr_sim_tables.h"
#include "screamerrally/sr_sim_drive.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* DTR records are whitespace-delimited; an asterisk starts a DOS line comment.
 * Use the original four-byte integer and floating representations per field. */
static int section_words(const char *text, size_t size, const char *section,
                         const char *fields, size_t rows, uint32_t *words)
{
    size_t cursor=0, count=0, width=strlen(fields), length=strlen(section);
    int active=0;
    while (cursor<size) {
        if (isspace((unsigned char)text[cursor])) { cursor++; continue; }
        if (text[cursor]=='*') {
            while (cursor<size && text[cursor]!='\n' && text[cursor]!='\r') cursor++;
            continue;
        }
        size_t begin=cursor;
        while (cursor<size && !isspace((unsigned char)text[cursor]) && text[cursor]!='*') cursor++;
        const char *token=text+begin;
        size_t n=cursor-begin;
        if (!active) {
            active=n==length && !memcmp(token,section,length);
            continue;
        }
        if (n==8 && !memcmp(token,"END_LIST",8)) return count==rows*width;
        if (n<2 || n>=64 || count>=rows*width || *token!=fields[count%width]) return 0;
        if (*token=='f') {
            float value;
            if (!rally_decimal_read(token+1,n-1,&value)) return 0;
            memcpy(words+count,&value,sizeof value);
        } else {
            char buffer[64], *end;
            memcpy(buffer,token+1,n-1);
            buffer[n-1]=0;
            errno=0;
            long value=strtol(buffer,&end,10);
            if (end!=buffer+n-1 || errno==ERANGE || value<INT32_MIN || value>INT32_MAX) return 0;
            words[count]=(uint32_t)(int32_t)value;
        }
        count++;
    }
    return 0;
}

int rally_race_tables_read(rally_race_tables *out, const char *cars, size_t car_size,
                           const char *dash, size_t dash_size, const char *misc, size_t misc_size)
{
    rally_race_tables tables;
    uint32_t tracks[7], dashboards[8*22];
    if (!out || !cars || !dash || !misc ||
        rally_car_specs_read(cars,car_size,tables.cars)!=RALLY_CAR_SPECS ||
        !section_words(dash,dash_size,"CRUSCOTTI","ddddffddddffdddddddddd",8,dashboards) ||
        !rally_competition_read(misc,misc_size,&tables.competition) ||
        !section_words(misc,misc_size,"CD_TRACKS","d",7,tracks) ||
        !rally_damage_factors_read(misc,misc_size,tables.damage)) return 0;
    memcpy(tables.dashboards,dashboards,sizeof dashboards);
    for (int i=0;i<7;i++) {
        if (tracks[i]<2 || tracks[i]>99) return 0;
        tables.cd_tracks[i]=(int)tracks[i];
    }
    *out=tables;
    return 1;
}
