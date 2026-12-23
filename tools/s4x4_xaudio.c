/* XAudio 3.2 commands issued by the GOG GL binary. The guest owns the
 * notification window. Decode the supplied MP3 with OpenScreamer's dr_mp3
 * and feed the same POD PCM mixer used by the game's DirectSound buffers. */
#include <SDL2/SDL.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"
#define DR_MP3_IMPLEMENTATION
#define DRMP3_API static
#include "../port/src/third_party/dr_mp3.h"

enum { READY=0x9040, STATE=0x9045 };
typedef struct Player {
    uint32_t token, window, output_window;
    drmp3 decoder;
    int opened, stream, output_selected;
    SDL_Thread *thread;
    SDL_atomic_t stopping, ended, volume, priority;
    struct Player *next;
} Player;

static Player *players;
static Player *lookup(uint32_t token)
{
    for (Player *p=players;p;p=p->next)
        if (p->token==token) return p;
    return NULL;
}

static void notify(Player *p,unsigned msg,unsigned state)
{
    if (p->window) hle_post_message(p->window,msg,state,0);
}

/* Only the guest thread accesses the handle list, posts to guest windows or
 * manipulates stream lifetime. The worker never touches guest memory. */
static int decode(void *arg)
{
    Player *p=arg;
    int priority=-1, first=1;
    int16_t pcm[2048*2];
    while (!SDL_AtomicGet(&p->stopping)) {
        int requested=SDL_AtomicGet(&p->priority);
        if (priority!=requested) {
            SDL_SetThreadPriority(requested<2 ? SDL_THREAD_PRIORITY_LOW :
                                  requested==2 ? SDL_THREAD_PRIORITY_NORMAL : SDL_THREAD_PRIORITY_HIGH);
            priority=requested;
        }
        if (hle_audio_stream_queued(p->stream)>8192) { SDL_Delay(8); continue; }
        int frames=(int)drmp3_read_pcm_frames_s16(&p->decoder,2048,pcm);
        if (!frames) {
            while (!SDL_AtomicGet(&p->stopping) && hle_audio_stream_queued(p->stream)>0) SDL_Delay(8);
            SDL_AtomicSet(&p->ended,1);
            break;
        }
        int gain=SDL_AtomicGet(&p->volume);
        for (unsigned i=0;i<(unsigned)frames*p->decoder.channels;i++)
            pcm[i]=(int16_t)((int)pcm[i]*gain/100);
        hle_audio_stream_push(p->stream,pcm,frames);
        if (first) {
            fprintf(stderr,"XAudio PCM %u Hz %u channels queued %d frames\n",
                    p->decoder.sampleRate,p->decoder.channels,frames);
            first=0;
        }
    }
    return 0;
}

static void stop(Player *p)
{
    if (p->thread) {
        SDL_AtomicSet(&p->stopping,1);
        SDL_WaitThread(p->thread,NULL);
        p->thread=NULL;
    }
    if (p->stream>=0) hle_audio_stream_close(p->stream);
    p->stream=-1;
    SDL_AtomicSet(&p->ended,0);
    if (p->opened) drmp3_seek_to_pcm_frame(&p->decoder,0);
}

void s4x4_music_poll(void)
{
    for (Player *p=players;p;p=p->next) {
        if (SDL_AtomicGet(&p->ended)) { stop(p); notify(p,STATE,3); }
    }
}

int s4x4_music_has_pcm(uint32_t token)
{
    Player *p=lookup(token);
    return p && p->stream>=0 && hle_audio_stream_queued(p->stream)>0;
}

static int open_track(Player *p,const char *path)
{
    char native[PATH_MAX];
    stop(p);
    if (p->opened) drmp3_uninit(&p->decoder);
    p->opened=0;
    if (!path || !hle_host_path(path,native,sizeof native) || !drmp3_init_file(&p->decoder,native,NULL))
        return -500;
    if (p->decoder.channels>2 || !p->decoder.channels) {
        drmp3_uninit(&p->decoder);
        return -600;
    }
    p->opened=1;
    fprintf(stderr,"XAudio opened %s (%u Hz, %u channels)\n",path,p->decoder.sampleRate,p->decoder.channels);
    return 0;
}

static int play(Player *p)
{
    if (p->thread) return 0;
    if (!p->opened) return -500;
    p->stream=hle_audio_stream_open(p->decoder.sampleRate,p->decoder.channels);
    if (p->stream<0) return -500;
    SDL_AtomicSet(&p->stopping,0);
    p->thread=SDL_CreateThread(decode,"Screamer 4x4 music",p);
    if (!p->thread) { stop(p); return -100; }
    notify(p,STATE,1);
    return 0;
}

static void destroy_player(Player *p)
{
    stop(p);
    if (p->opened) drmp3_uninit(&p->decoder);
    hle_heap_free(hle_ptr(p->token));
    free(p);
}
static void close_players(void)
{
    while (players) {
        Player *p=players;
        players=p->next;
        destroy_player(p);
    }
}

static void version(void) { RET(A32(0)==2 ? 0x30200 : A32(0)==1 ? 0x30100 : 0,1); }
static void player_new(void)
{
    if (!A32(0) || !A32(1)) RET(-101,2);
    MEM32(A32(0))=0;
    Player *p=calloc(1,sizeof *p);
    if (!p) RET(-100,2);
    p->token=hle_va(hle_alloc(8));
    if (!p->token) { free(p); RET(-100,2); }
    p->window=MEM32(A32(1)); p->stream=-1;
    SDL_AtomicSet(&p->volume,100);
    SDL_AtomicSet(&p->priority,2);
    static int cleanup_registered;
    if (!cleanup_registered) {
        if (atexit(close_players)!=0) { destroy_player(p); RET(-100,2); }
        cleanup_registered=1;
    }
    p->next=players; players=p;
    MEM32(A32(0))=p->token;
    notify(p,READY,0);
    RET(0,2);
}
static void player_delete(void)
{
    Player **link=&players;
    while (*link && (*link)->token!=A32(0)) link=&(*link)->next;
    Player *p=*link;
    if (!p) RET(-101,1);
    *link=p->next;
    destroy_player(p);
    RET(0,1);
}
static void priority(void)
{
    Player *p=lookup(A32(0));
    if (!p || A32(1)>4) RET(-101,2);
    SDL_AtomicSet(&p->priority,A32(1));
    RET(0,2);
}
static void error_string(void)
{
    static const struct { int code; const char *message; } errors[]={
        {0,"success"},{-100,"out of memory"},{-101,"invalid parameter"},
        {-306,"invalid message"},{-500,"open failed"},{-600,"invalid frame"}
    };
    static uint32_t strings[sizeof errors/sizeof *errors+1];
    size_t i=0,count=sizeof errors/sizeof *errors;
    while (i<count && errors[i].code!=(int32_t)A32(0)) i++;
    if (!strings[i]) strings[i]=hle_guest_strdup(i<count ? errors[i].message : "unknown error");
    RET(strings[i],1);
}
static void to_message(void)
{
    if (!lookup(A32(0)) || !A32(1)) RET(-101,5);
    if (A32(2)!=READY && A32(2)!=STATE) RET(-306,5);
    MEM32(A32(1))=A32(2)-0x9000;
    if (A32(2)==STATE) MEM8(A32(1)+4)=A32(3);
    RET(0,5);
}
static void send_control(void)
{
    /* The DLL's variadic control_message_send is cdecl. Only pop the return
     * address. Every other export in this table is stdcall. */
    Player *p=lookup(A32(0));
    if (!p) RET(-101,0);
    int result=0;
    switch (A32(1)) {
    case 3: result=play(p); break;
    case 5: stop(p); notify(p,STATE,0); break;
    case 7: result=open_track(p,ASTR(2)); break;
    case 0x1a:
        p->output_selected=A32(2) && !strcmp(ASTR(2),"dsound_output_module_register@xa_dsound_output.dll");
        if (!p->output_selected) result=-700;
        break;
    case 0x1f:
        if (A32(2) && !strcmp(ASTR(2),"OUTPUT.DIRECTSOUND.WINDOW") && hle_is_window(A32(3))) p->output_window=A32(3);
        else result=-800;
        break;
    case 0x1d:
        if (A32(2)!=1 || !p->output_selected) result=-101;
        break;
    case 0x30:
        if (A32(3)<=100) SDL_AtomicSet(&p->volume,A32(3));
        break;
    default: result=-306; break;
    }
    if (win32hle_trace) fprintf(stderr,"XAudio command %02x result %d\n",A32(1),result);
    RET(result,0);
}

const win32hle_shim s4x4_xaudio_shims[]={
    {"xaudio_get_api_version",version},{"player_new",player_new},{"player_delete",player_delete},
    {"player_set_priority",priority},{"xaudio_error_string",error_string},
    {"control_win32_params_to_message",to_message},{"control_message_send",send_control},{NULL,NULL}
};
