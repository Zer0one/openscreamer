/* Screamer Rally content contract. No frontend or executable dependencies. */
#pragma once
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
enum { OS_GAME_SCREAMER=1, OS_GAME_SCREAMER2=2, OS_GAME_RALLY=3 };
static inline const char *os_content_name(int game) {
    return game==OS_GAME_RALLY?"Screamer Rally":game==OS_GAME_SCREAMER2?"Screamer 2":"Screamer";
}
static inline const char *os_content_slug(int game) {
    return game==OS_GAME_RALLY?"screamerrally":game==OS_GAME_SCREAMER2?"screamer2":"screamer";
}
enum { RALLY_MEMORY_INSUFFICIENT=-1, RALLY_MEMORY_ENHANCED=0, RALLY_MEMORY_REDUCED=1 };

/* The DOS main reads argv[1] only. STARTL prints "Forcing 8Mb" for
 * /8MEGS and bypasses both writes to the initially zero resource flag. */
static inline int os_rally_memory_profile(uint64_t bytes, int indexed_low, const char *argument)
{
    if (argument && (!strcmp(argument,"/NOCHECKMEM") || (indexed_low && !strcmp(argument,"/8MEGS"))))
        return RALLY_MEMORY_ENHANCED;
    if (bytes < 10000000) return RALLY_MEMORY_INSUFFICIENT;
    return bytes < 16000000 ? RALLY_MEMORY_REDUCED : RALLY_MEMORY_ENHANCED;
}

/* STRT3FX 0x541c7, indexed by zero-based circuit for the track bank. */
static inline float os_rally_track_texture_quality(int profile, int track)
{
    static const float quality[7]={.9f,1.f,.85f,.73f,.9f,.9f,1.f};
    return profile==RALLY_MEMORY_REDUCED && track>=1 && track<=7 ? quality[track-1] : 1.f;
}

typedef struct { char graphics[64], geometry[16], materials[96], sky[96], cars[32], car[64], environment[64]; } os_rally_paths;
static inline int os_rally_content_paths(os_rally_paths *p,int track,int high_detail,int colors,int car,int condition) {
    if(!p||track<1||track>7||colors<1||colors>2||car<1||car>5||condition<0||condition>2)return 0;
    snprintf(p->graphics,sizeof p->graphics,"build/dec/MAP%d%d",track,colors);
    snprintf(p->geometry,sizeof p->geometry,"MAP%d%c",track,high_detail?'H':'L');
    snprintf(p->materials,sizeof p->materials,"%s/MAP%d.MLB",p->graphics,track);
    snprintf(p->sky,sizeof p->sky,"%s/MAP%d%d.BCK",p->graphics,track,condition&1);
    snprintf(p->cars,sizeof p->cars,"build/dec/CARS1%d%d",condition&1,colors);
    snprintf(p->car,sizeof p->car,"%s/AUTO%d",p->cars,car);
    snprintf(p->environment,sizeof p->environment,"build/dec/ENVP%d%d%d/ENV.MLB",track,condition&1,colors);
    return 1;
}
