/* Exercise playback independently of how far the original menus can boot. */
#include <SDL2/SDL.h>
#include <stdio.h>
#include "win32hle.h"

int s4x4_check_music(void)
{
    uint32_t mem=hle_va(hle_alloc(32)), window=mem+4, version=2;
    uint32_t create[]={mem,window}, send=hle_resolve("control_message_send");
    int ok=mem && hle_call_guest(hle_resolve("xaudio_get_api_version"),1,&version)==0x30200 &&
           hle_call_guest(hle_resolve("player_new"),2,create)==0;
    if (!ok) return 1;
    uint32_t token=MEM32(mem), track=hle_guest_strdup("Music\\menu.mp3");
    uint32_t open[]={token,7,track}, play[]={token,3}, volume[]={token,0x30,255,80,255};
    uint32_t msg[]={token,mem+8,0x9045,3,0};
    ok=token && !hle_call_guest(send,3,open) && !hle_call_guest(send,5,volume) &&
       !hle_call_guest(send,2,play) && !hle_call_guest(hle_resolve("control_win32_params_to_message"),5,msg) &&
       MEM32(mem+8)==0x45 && MEM8(mem+12)==3;
    /* Wait for PCM produced by this player to reach POD's audio stream. */
    extern int s4x4_music_has_pcm(uint32_t);
    Uint64 start=SDL_GetTicks64();
    while (ok && !s4x4_music_has_pcm(token) && SDL_GetTicks64()-start<1000) SDL_Delay(5);
    ok=ok && s4x4_music_has_pcm(token);
    uint32_t stop[]={token,5};
    ok=ok && !hle_call_guest(send,2,stop);
    int deleted=hle_call_guest(hle_resolve("player_delete"),1,&token);
    ok=ok && !deleted && (int)hle_call_guest(send,2,play)<0;
    hle_heap_free(hle_ptr(track));
    hle_heap_free(hle_ptr(mem));
    fprintf(stderr,"XAudio GOG MP3 to POD PCM, state notification and lifetime %s\n",ok?"PASS":"FAIL");
    return ok?0:1;
}
