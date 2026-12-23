/* The game dynamically asks its GOG movie DLL for playmovie before creating
 * the game window. Play the supplied Indeo 5 AVI on a separate SDL drawable,
 * mixing its interleaved PCM through POD. Nothing here owns the game's WGL. */
#include <SDL2/SDL.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/adler32.h>
#include <libswscale/swscale.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <string.h>
#include "win32hle.h"

typedef struct {
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    struct SwsContext *scale;
    uint8_t *rgba;
    int width,height,pitch,frames,test_skip;
    uint32_t checksum;
    Uint64 start;
    AVRational time_base;
} Movie;

static int skip_requested(void)
{
    SDL_Event ev;
    while (SDL_PollEvent(&ev))
        if (ev.type==SDL_QUIT || ev.type==SDL_KEYDOWN || ev.type==SDL_MOUSEBUTTONDOWN ||
            (ev.type==SDL_WINDOWEVENT && ev.window.event==SDL_WINDOWEVENT_CLOSE)) return 1;
    return 0;
}

/* Negative signals a decoder/display error. Positive signals user skip. */
static int present(Movie *m,const AVFrame *frame)
{
    if (frame->width!=m->width || frame->height!=m->height) return -1;
    int64_t pts=frame->best_effort_timestamp;
    int64_t ms=pts==AV_NOPTS_VALUE ? 40LL*m->frames : av_rescale_q(pts,m->time_base,(AVRational){1,1000});
    if (ms<0 || ms>3600000) return -1;
    while (SDL_GetTicks64()-m->start<(uint64_t)ms) {
        if (skip_requested()) return 1;
        SDL_Delay(2);
    }
    if (skip_requested()) return 1;
    m->scale=sws_getCachedContext(m->scale,m->width,m->height,frame->format,m->width,m->height,
                                  AV_PIX_FMT_RGBA,SWS_BILINEAR,NULL,NULL,NULL);
    if (!m->scale) return -1;
    uint8_t *planes[]={m->rgba,NULL,NULL,NULL};
    int strides[]={m->pitch,0,0,0};
    if (sws_scale(m->scale,(const uint8_t *const *)frame->data,frame->linesize,0,m->height,planes,strides)!=m->height ||
        SDL_UpdateTexture(m->texture,NULL,m->rgba,m->pitch)<0 || SDL_RenderCopy(m->renderer,m->texture,NULL,NULL)<0)
        return -1;
    SDL_RenderPresent(m->renderer);
    ++m->frames;
    if (m->frames==m->test_skip) {
        m->checksum=av_adler32_update(1,m->rgba,(size_t)m->pitch*m->height);
        SDL_Event key={.type=SDL_KEYDOWN};
        key.key.keysym.sym=SDLK_ESCAPE;
        if (SDL_PushEvent(&key)<0) return -1;
    }
    return 0;
}

static int receive(Movie *m,AVCodecContext *codec,AVFrame *frame)
{
    int status;
    while (!(status=avcodec_receive_frame(codec,frame))) {
        int r=present(m,frame);
        av_frame_unref(frame);
        if (r) return r;
    }
    return status==AVERROR(EAGAIN) || status==AVERROR_EOF ? 0 : -1;
}

static int play(const char *path)
{
    AVFormatContext *fmt=NULL;
    AVCodecContext *codec=NULL;
    AVFrame *frame=NULL;
    AVPacket *packet=NULL;
    SDL_Window *window=NULL;
    int stream=-1,video_sdl=0,status=-1;
    int64_t audio_frames=0;
    Movie m={0};
    if (avformat_open_input(&fmt,path,NULL,NULL)<0 || avformat_find_stream_info(fmt,NULL)<0) goto done;
    int v=av_find_best_stream(fmt,AVMEDIA_TYPE_VIDEO,-1,-1,NULL,0);
    int a=av_find_best_stream(fmt,AVMEDIA_TYPE_AUDIO,-1,-1,NULL,0);
    if (v<0 || a<0) goto done;
    AVCodecParameters *vp=fmt->streams[v]->codecpar,*ap=fmt->streams[a]->codecpar;
    if (vp->codec_id!=AV_CODEC_ID_INDEO5 || vp->width<=0 || vp->width>2048 || vp->height<=0 ||
        vp->height>2048 || ap->codec_id!=AV_CODEC_ID_PCM_S16LE || ap->ch_layout.nb_channels!=2 ||
        ap->sample_rate<=0) goto done;
    const AVCodec *decoder=avcodec_find_decoder(vp->codec_id);
    if (!decoder || !(codec=avcodec_alloc_context3(decoder)) || avcodec_parameters_to_context(codec,vp)<0 ||
        avcodec_open2(codec,decoder,NULL)<0) goto done;
    m.width=vp->width; m.height=vp->height; m.pitch=m.width*4; m.time_base=fmt->streams[v]->time_base;
    const char *skip=getenv("S4X4_INTRO_TEST_FRAMES");
    if (skip) m.test_skip=atoi(skip);
    if (SDL_InitSubSystem(SDL_INIT_VIDEO)<0) goto done;
    video_sdl=1;
    window=SDL_CreateWindow("Screamer 4x4",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,
                            640,480,skip ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN);
    if (!window || !(m.renderer=SDL_CreateRenderer(window,-1,0))) goto done;
    m.texture=SDL_CreateTexture(m.renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,m.width,m.height);
    m.rgba=malloc((size_t)m.pitch*m.height);
    frame=av_frame_alloc(); packet=av_packet_alloc();
    if (!m.texture || !m.rgba || !frame || !packet) goto done;
    stream=hle_audio_stream_open(ap->sample_rate,2);
    m.start=SDL_GetTicks64();
    int read;
    while ((read=av_read_frame(fmt,packet))>=0) {
        if (packet->stream_index==v) {
            if (avcodec_send_packet(codec,packet)<0) { status=-1; break; }
            status=receive(&m,codec,frame);
            if (status) break;
        } else if (packet->stream_index==a && stream>=0) {
            if (packet->size%4) {status=-1;break;}
            int frames=packet->size/4;
            hle_audio_stream_push(stream,(int16_t *)packet->data,frames);
            audio_frames+=frames;
        }
        av_packet_unref(packet);
    }
    if (read<0) {
        status=-1;
        if (read==AVERROR_EOF && avcodec_send_packet(codec,NULL)>=0) status=receive(&m,codec,frame);
    }

done:
    fprintf(stderr,"4x4 movie frames=%d pcm_frames=%lld rgba_adler32=%08x result=%s\n",
            m.frames,(long long)audio_frames,m.checksum,status>0?"skip":status==0?"end":"error");
    if (stream>=0) hle_audio_stream_close(stream);
    av_packet_free(&packet); av_frame_free(&frame);
    sws_freeContext(m.scale); free(m.rgba);
    if (m.texture) SDL_DestroyTexture(m.texture);
    if (m.renderer) SDL_DestroyRenderer(m.renderer);
    if (window) SDL_DestroyWindow(window);
    if (video_sdl) SDL_QuitSubSystem(SDL_INIT_VIDEO);
    avcodec_free_context(&codec); avformat_close_input(&fmt);
    return status>=0 && m.frames>0;
}

static void playmovie(void)
{
    char path[PATH_MAX];
    if (!A32(0) || !hle_host_path(ASTR(0),path,sizeof path)) RET(0,1);
    RET(play(path),1);
}

static void resolve(void)
{
    /* POD's GetProcAddress only resolves system modules. Extend exactly the
     * single export of this loaded non-system DLL that the game requests. */
    if (A32(1)>=65536 && !strcmp(ASTR(1),"playmovie")) {
        uint32_t name=hle_scratch(512),args[]={A32(0),name,512};
        if (hle_call_guest(hle_resolve("GetModuleFileNameA"),3,args)) {
            const char *path=hle_ptr(name),*base=strrchr(path,'\\');
            if (!strcasecmp(base ? base+1 : path,"mvplr.dll")) RET(hle_resolve("s4x4.movie.playmovie"),2);
        }
    }
    for (const win32hle_shim *s=win32hle_module;s->name;s++)
        if (!strcmp(s->name,"GetProcAddress")) { s->fn(); return; }
    RET(0,2);
}
const win32hle_shim s4x4_movie_shims[]={
    {"GetProcAddress",resolve},{"s4x4.movie.playmovie",playmovie},{NULL,NULL}
};
