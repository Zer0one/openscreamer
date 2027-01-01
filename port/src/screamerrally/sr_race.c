#include "engine/state.h"
#include "common/maths.h"
#include "common/detail.h"
#include "common/own_texts.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/flow.h"
#include "engine/keys.h"
#include "engine/player_input.h"
#include "engine/render_format.h"
#include "host/clock.h"
#include "host/controls.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/art.h"
#include "common/backdrop.h"
#include "common/between.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/glide/gpu_backend.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/path.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/sound.h"
#include "common/text.h"
#include "common/track.h"
#include "common/view.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_hud.h"
#include "screamerrally/sr_draw_effects.h"
#include "screamerrally/sr_hud.h"
#include "screamerrally/sr_hud_battle_result.h"
#include "screamerrally/sr_hud_champ_result.h"
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_hud_scores.h"
#include "screamerrally/sr_menu_attract.h"
#include "screamerrally/sr_menu_attract_draw.h"
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_menu_text.h"
#include "screamerrally/sr_pause.h"
#include "screamerrally/sr_pause_host.h"
#include "screamerrally/sr_race.h"
#include "screamerrally/sr_race_attack.h"
#include "screamerrally/sr_race_camera.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_race_loading.h"
#include "screamerrally/sr_race_trackside.h"
#include "screamerrally/sr_replay_dos.h"
#include "screamerrally/sr_save_choice.h"
#include "screamerrally/sr_save_host.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_sim_clock.h"
#include "screamerrally/sr_sim_drive.h"
#include "screamerrally/sr_sim_laps.h"
#include "screamerrally/sr_sim_smoke.h"
#include "screamerrally/sr_sound.h"
#include "screamerrally/sr_world_path.h"

int sr_bkk_load(sr_bkk *asset,const char *file)
{
 FILE *f=fopen(file,"rb");
 if(!f)return 0;
 uint8_t header[24],palette[512];
 int ok=fread(header,1,sizeof header,f)==sizeof header && !memcmp(header,"VK56",4);
 unsigned w=ok?sr_ui_get32(header+8):0,h=ok?sr_ui_get32(header+12):0;
 ok=w && w<=640 && h && h<=400 && sr_ui_get32(header+16)==w*h &&
    fread(palette,1,sizeof palette,f)==sizeof palette;
 uint8_t *pixels=ok?malloc(w*h):NULL;
 ok=pixels && fread(pixels,1,w*h,f)==w*h;
 fclose(f);
 if(!ok){free(pixels);return 0;}
 asset->pixels=pixels;asset->width=w;asset->height=h;
 for(int i=0;i<256;i++)asset->palette[i]=os_read16(palette+i*2);
 return 1;
}

void sr_bkk_draw(const sr_bkk *asset)
{
 os_pixel colours[256];
 for(int i=0;i<256;i++){
  uint16_t c=asset->palette[i];
  colours[i]=os_pixel565(c);
  if(os_highcolor())g_pal[i]=os_rgb565(c);
 }
 unsigned w=asset->width,h=asset->height;
 int glide_resize=os_renderer() && FB_H==480 && h==400;
 for(int y=0;y<FB_H;y++){
  unsigned row=glide_resize?(unsigned)glide_sprite_row(y,h,FB_H):y*h/FB_H;
  for(int x=0;x<FB_W;x++)fb[y*FB_W+x]=colours[asset->pixels[row*w+x*w/FB_W]];
 }
}

static int sr_read_backdrop(const char *file)
{
 sr_bkk asset={0};
 if(!sr_bkk_load(&asset,file))return 0;
 sr_bkk_draw(&asset);
 free(asset.pixels);
 return 1;
}

/* Upload the 2D game surface before the main track geometry is read. The
 * window keeps displaying it while the race resources replace the menu banks.
 * With a window the picture is handed over for the host to show and its rows stay
 * in force until then: *rows_back is what FB_H goes back to after it. */
static int sr_race_loading(int track,int category,int window,const char *capture,int *rows_back)
{
 char path[96],records[2][32];
 sr_text_line texts[22];
 snprintf(path,sizeof path,"build/dec/GRAF2/LOAD_%d%c.BKK",track,g_s==2?'H':'L');
 int height=FB_H;
 /* STRT3FX stretches the picture over the 480 lines of the Voodoo buffer and
  * moves the four texts with it, but writes their letters at their own size. */
 const int glide=os_renderer() && FB_W==640;
 FB_H=glide?480:200*g_s;
 int ok=sr_read_backdrop(path);
 if(ok && (unsigned)category<3){
  g_fnt_file="build/dec/GRAF2/MENUL.FNT";
  g_spr_file="build/dec/GRAF2/MENUL.SPR";
  hud_load_format(1);
  int laps=sr_ui->link.racing?sr_ui->order.choice.laps:sr_ui->profile.choice.laps;
  int length=sr_lap_slot(laps);
  ok=g_nfont>=3 && sr_load_local_text("build/dec/LOCAL/STRINGS.TXT",texts,22)==22
     && sr_loading_records(&sr_ui->profile.scores,category,track-1,length,records);
  if(ok){
   int offset=g_oy,clip[4];
   memcpy(clip,g_clip,sizeof clip);
   g_oy=0;g_clip[0]=g_clip[2]=0;g_clip[1]=FB_W;g_clip[3]=FB_H;
   const char *lines[]={texts[20],records[0],texts[21],records[1]};
   const int y[]={72,84,112,124};
   int native=g_hud_native,sr_text=g_rally_race_text;
   g_hud_native=1;g_rally_race_text=1;
   for(int i=0;i<4;i++){
    int font=(i&1)?1:2;
    int width=s2_text_wide(lines[i],font,2);
    int x=((320-width/g_s)>>1)*g_s;
    s2_text(x,glide?glide_hud_y(y[i]*g_s):y[i]*g_s,lines[i],font,1,2);
   }
   g_hud_native=native;g_rally_race_text=sr_text;
   g_oy=offset;memcpy(g_clip,clip,sizeof clip);
  }
 }
 if(ok && capture)write_ppm(capture);
 if(ok && window){
  if(host_picture(FB_W,FB_H)){show_picture();*rows_back=height;return 1;}
  ok=0;
 }
 FB_H=height;
 return ok;
}
/* 0x12a77 publishes the camera angles as truncated turn-table indices.
 * Both endpoints have already passed through this step when interpolating
 * between fixed simulation updates for presentation. */
static float sr_camera_render_angle(float before,float now,float alpha)
{
 return angle_between(sr_model_angle(before),sr_model_angle(now),alpha);
}
static camera sr_scene_camera(const sr_host_camera *chase,float alpha)
{
    camera out={0};
    const sr_chase_pose *before=&chase->previous,*now=&chase->current;
    out.x=value_between(before->position[0],now->position[0],alpha);
    out.y=value_between(before->position[2],now->position[2],alpha);
    out.z=value_between(before->position[1],now->position[1],alpha);
    out.yaw=sr_camera_render_angle(before->yaw,now->yaw,alpha)-1.57079637f;
    out.pitch=half_turn(sr_camera_render_angle(before->pitch,now->pitch,alpha));
    out.roll=-half_turn(sr_camera_render_angle(before->roll,now->roll,alpha));
    return out;
}

/* STARTL 0x6d720 copies every second source column, from right to left
 * in the main picture. The camera extent at 0x139cf is also the row count. */
static void sr_render_mirror(const camera *rear,const sky *backdrop)
{
    static os_pixel scratch[FB_MAXW*FB_MAXH];
    static int32_t trim[FB_MAXW*FB_MAXH];
    static int art;                         /* the mirror's frame is in `trim` (1), or could not be read (-1): this part's, not a state's */
    int *art_ready=&art;
    os_pixel *surface=fb;
    int height=FB_H,rows=g_vh,projection=g_rally_race_projection;
    float centre=g_cy,focal=g_focal_y,focal_x=g_focal_x;
    const int extent=35*g_s;
    const int glide=os_renderer()!=0;
    if(!glide){
        FB_H=extent;
        g_rally_race_projection=RALLY_PROJECT_SOFTWARE_MIRROR;
        g_focal_x=g_focal_y=128.f*g_s;
    }
    g_vh=glide?84:extent;
    g_cy=glide?(28+45)*1.2f-34:(int)(extent*.65);
    g_focal_y*=.5f;
    g_hide=g_car+sr_race_session.own;
    g_mirror_pass=1;
    fb=scratch;
    render_frame(rear,backdrop);
    fb=surface;FB_H=height;g_vh=rows;g_cy=centre;g_focal_y=focal;
    g_hide=NULL;g_mirror_pass=0;g_focal_x=focal_x;g_rally_race_projection=projection;
    if(glide){
        for(int y=0;y<84;y++)memcpy(fb+(34+y)*FB_W+161,scratch+y*FB_W,320*sizeof *fb);
    }else for(int y=0;y<extent;y++){
        os_pixel *right=fb+(14*g_s+y)*FB_W+240*g_s;
        for(int x=0;x<FB_W/2;x++)right[-x]=scratch[y*FB_W+2*x];
    }
    if(!*art_ready){
        char path[64];
        snprintf(path,sizeof path,"build/dec/GAME%d/MIRROR_%c.PKC",os_highcolor()?2:1,g_s==2?'H':'L');
        *art_ready=pkc_load(path,trim)?1:-1;
        g_pkc_loads++;
    }
    if(*art_ready<=0)return;
    if(glide){
        /* 0xc040b expands the complete 640x400 PKC before encoding the
         * transparency runs in the 640x480 upload. */
        for(int row=0;row<FB_H;row++){
            int source=glide_sprite_row(row,400,480);
            for(int x=0;x<FB_W;x++){
                int32_t pixel=trim[source*FB_W+x];
                if(pixel>=0)fb[row*FB_W+x]=(os_pixel)pixel;
            }
        }
    }else{LAY_TOP();pkc_draw(trim);}
}

/* STARTL 0x23b50 and STRT3FX 0x34af4. Each viewport has its own
 * depth pass. Preserve physical Voodoo pixel density for triangles. */
static void sr_battle_render_views(const camera views[2],const sky *backdrop,
                                     int first_view,int second_view)
{
    os_pixel *surface=fb;
    const int height=FB_H, previous_rows=g_vh;
    const float previous_centre=g_cy;
    const int logical_half=100*g_s;
    const int half=height/2;
    const int extent=logical_half-2;
    const int centre=(int)(extent*.65);
    int modes[2]={first_view,second_view};
    FB_H=half;
    g_vh=(extent+1)*half/logical_half;
    g_cy=(float)centre*half/logical_half;
    g_rally_projection_rows=half*400/logical_half;
    g_rally_projection_centre=centre;
    g_rally_backdrop_rows=extent;
    for(int player=0;player<2;player++){
        fb=surface+(size_t)player*half*FB_W;
        g_hide=(modes[player]==2 || modes[player]==5)?g_car+player:NULL;
        render_frame(&views[player],backdrop);
        if(sr_turns){                       /* (each view by itself, the rows it has) */
            FB_H=g_vh;
            picture_turn(sr_turns&0x10,sr_turns&0x20);
            FB_H=half;
        }
    }
    g_rally_backdrop_rows=400;
    fb=surface;FB_H=height;g_vh=previous_rows;g_cy=previous_centre;
    g_hide=NULL;g_rally_projection_rows=height;g_rally_projection_centre=os_renderer()?260:130*g_s;
    /* High builds also issue the clipped line at 400. Map source rows
     * onto the output once, including the Voodoo 400-to-480 lookup. */
    for(int y=0;y<height;y++){
        int row=y*200*g_s/height;
        int clear=g_s==1?(row==99 || row==199):
                  ((row>=198 && row<=202) || row>=398);
        if(clear)os_pixels_fill(fb+(size_t)y*FB_W,os_highcolor()?os_pixel565(0):0,FB_W);
    }
}
/*
 * A RACE, FROM ONE PICTURE TO THE NEXT.  What the race keeps while it lasts -- the choices it
 * began with, the car driven and its cameras, the clocks, what is held and what is paused -- is
 * this record: memory of the part, made when it begins and gone with it (engine/flow.h).
 */
typedef struct {
    int argc,arg_track;                     /* the part's arguments, as far as they are numbers: how many, and the circuit */
    int stage;                              /* which piece of a turn is next (sr_race_step) */
    int started;                            /* the linked machines' race: its first word is out */
    int rows_back;                          /* the loading picture waits to be shown: the rows of the picture to put back after it */
    /* what kind of race, and the tests' switches */
    int ranked_playback,demo,battle,arcade,championship,solo_scores;
    const char *demo_script,*battle_capture,*race_capture,*race_keys,*shot;
    int capture_headless,demo_headless;
    float capture_dt;
    int track,car,condition,level,detail,window,drive_mode,original_projection;
    os_rally_paths paths;
    sky backdrop;
    path *route;
    mesh *vehicle;
    /* the car driven, its look and the cameras */
    sr_drive drive,start_drive;
    car_pose sr_pose;
    rally_reflection_motion slide[SR_ENTRANTS+1];
    sr_host_camera chase;
    float preview_phase,*mesh_phase;
    int mirror_held,follow_held;
    float at,orbit,eye;                     /* the viewer without a race: where along the road, and from where */
    /* the race's clocks */
    int timed;
    int between;                        /* drawn between two frames of the game (sr_race_time) */
    int steps;                          /* its frames a second (sr_race_steps) */
    int more;                           /* how many frames this picture still has after the one in hand */
    unsigned shares;                    /* ... how many there were since the clock was set (sr_race_share) */
    uint64_t picture_at;                /* the tick of the last picture drawn between two frames */
    uint64_t last,race_ticks;
    int clock_first;                    /* no frame yet since race_ticks was set (sr_clock_wait) */
    double accumulator;
    float replay_target,replay_step,attract_step;
    uint32_t effect_origin;
    /* where it stands */
    int running,paused,frames,physics_error,battle_result_input;
    sr_pause_screen pause_screen;
    FILE *trace;
    /* the attract race */
    sr_attract attract;
    sr_text_line credits[160];
    int credit_count,skip_demo;
    /* the turn in hand: what its later pieces take from the earlier ones */
    unsigned ticks;
    float dt;
    sr_clock_sample draw_time;
    sr_attract_frame overlay;
    int demo_done;
    int resumed;                            /* the pause was left in this turn */
    int leaving;                            /* a race of linked machines: this player goes, the others are told first */
    unsigned lasted;                        /* ... and what this machine's clock gave its last frame */
} sr_race;

/* what a piece of the race answers: 0 or more, the part is over with that answer and everything
   is let go already; or */
enum {
    SR_GO=-1,                               /* on to the next piece */
    SR_END=-2,                              /* the race is left: let go, and the part's answer is 0 */
    SR_PICTURE=-3,                          /* a picture was handed over: the host shows it, then the next piece */
    SR_FRAME=-4                             /* the picture has another frame of the game first (sr_race_next) */
};

/* THE BEGINNING, as far as the loading picture.  Standalone Rally content viewer (roadmap
 * R0/R1) and the race.  This host deliberately does not run Screamer 2's simulation, menus,
 * records or audio.  Shared content paths, mesh/scene loaders and the opaque GPU service remain
 * usable by other hosts. */
static int sr_race_begin(sr_race *r)
{
    sr_host_close();sr_session_on=0;sr_ui=os_slot(12);
    r->ranked_playback=sr_ui && sr_ui->order.from_menu && sr_ui->order.replay && sr_ui->dos_replay.count;
    r->mesh_phase=sr_ui?&sr_ui->race_mesh_phase:&r->preview_phase;
    sr_mirror_on=0;
    const char *mirrored=getenv("OS_MIRROR"),*upside_down=getenv("OS_UPDOWN");
    sr_turns=sr_ui && sr_ui->attract?0:(mirrored && atoi(mirrored)?0x10:0)|(upside_down && atoi(upside_down)?0x20:0);
    sr_rear_camera=(sr_host_camera){.view=5};
    r->demo=sr_ui && sr_ui->attract;
    r->battle=sr_ui && sr_ui->order.from_menu && sr_ui->battle_active;
    r->arcade=!r->demo && !r->battle && sr_ui && sr_ui->order.from_menu && sr_ui->order.choice.mode==SR_ARCADE;
    r->championship=!r->demo && !r->battle && sr_ui && sr_ui->order.from_menu && sr_ui->order.choice.mode==SR_CHAMPIONSHIP;
    r->solo_scores=r->arcade || r->championship || (!r->demo && !r->battle && sr_ui && sr_ui->order.from_menu && sr_ui->order.choice.mode==SR_TIME_ATTACK);
    sr_solo_finish_time=0;sr_result_scroll=(sr_score_scroll_state){0};
    sr_battle_choice=0;sr_battle_blink_origin=(uint32_t)host_ms();
    r->demo_script=r->demo && getenv("OS_RALLY_ATTRACT_TRACE")?getenv("OS_RALLY_MENU_SCRIPT"):NULL;
    r->battle_capture=r->battle?getenv("OS_RALLY_BATTLE_CAPTURE"):NULL;
    r->race_capture=!r->demo && sr_ui && sr_ui->order.from_menu?getenv("OS_RALLY_RACE_CAPTURE"):NULL;
    r->capture_headless=(r->battle_capture || r->race_capture) && host_no_screen_asked();
    r->race_keys=r->capture_headless?getenv("OS_RALLY_RACE_KEYS"):NULL;
    /* Legacy CSV traces still use a fixed-step accumulator. */
    r->capture_dt=r->capture_headless && getenv("OS_RALLY_CAPTURE_BATCH")?nextafterf(.08f,1.f):.04f;
    r->demo_headless=r->demo_script && host_no_screen_asked();
    memset(sr_dials,0,sizeof sr_dials);
    const sr_race_order *order=sr_race_order_now();           /* (the menu's, or the options': sr_race_order.h) */
    r->track=r->argc>2?r->arg_track:order->choice.track;
    r->car=order->choice.car;
    if(r->track<1||r->track>7||r->car<0||r->car>4){host_error("Rally viewer: track 1..7 and OS_CAR=0..4 required\n",NULL);return 1;}
    r->condition=order->choice.condition;
    if(r->condition<0 || r->condition>2){host_error("Rally: condition 0..2 required\n",NULL);return 1;}
    r->level=detail_race();
    r->detail=sr_ui && sr_ui->order.from_menu?sr_ui->order.choice.detail:detail_own(r->level);
    if(r->detail<DETAIL_HIGH)r->level=r->detail;                 /* (a replay of a race at less) */
    fb=malloc(sizeof *fb*FB_MAXW*(FB_MAXH+TALL_ROWS));
    idb=malloc(sizeof *idb*FB_MAXW*(FB_MAXH+TALL_ROWS));
    if(!fb||!idb)return 1;
    g_focal_x=112.f*g_s;g_focal_y=g_focal_x/g_yd*video_y_scale();
    if(!r->shot && !r->demo_headless && !r->capture_headless && !(sr_ui && sr_ui->order.from_menu && !r->demo && !r->battle && getenv("OS_RALLY_FAST_RACE"))){
        if(!host_window())os_fail(NULL);
        r->window=host_window_there();
        if(!r->window)return 1;
    }
    const char *loading_capture=getenv("OS_RALLY_LOADING_CAPTURE");
    if(!r->demo && sr_ui && sr_ui->order.from_menu && !sr_ui->order.replay
        && (r->window || loading_capture)){
        int category=r->battle?4:r->championship?0:r->arcade?1:sr_ui->order.choice.mode==SR_TIME_ATTACK?2:3;
        if(!sr_race_loading(r->track,category,r->window,loading_capture,&r->rows_back)){
            char why[80];snprintf(why,sizeof why,"Rally: failed to load track %d presentation\n",r->track);host_error(why,NULL);
            return 1;
        }
    }
    return r->rows_back?SR_PICTURE:SR_GO;
}

/* the rest of the beginning, with the loading picture on the screen: the circuit, the cars,
   the race itself, the cameras and the clocks */
static int sr_race_ready(sr_race *r)
{
    if(r->rows_back){FB_H=r->rows_back;r->rows_back=0;}
    if(r->window && !host_picture(FB_W,FB_H))return 1;
    if(!rally_load_visibility()){host_error("Rally: unreadable VIS.TAB\n",NULL);return 1;}
    if(!os_rally_content_paths(&r->paths,r->track,r->detail!=0,os_highcolor()?2:1,r->car+1,r->condition))return 1;
    char file[256];
    snprintf(file,sizeof file,"build/dec/MAP%d1/MAP%d.COL",r->track,r->track);pal_load(file);
    if(!os_highcolor()){
        /* The lookup tables use the six DAC bits. Expand them only when
         * presenting the indexed race framebuffer on an eight-bit display. */
        static uint32_t display_palette[256];
        for(int i=0;i<256;i++)
            display_palette[i]=g_pal[i]|((g_pal[i]>>6)&0x030303u);
        g_show_src=display_palette;
    }
    if(g_rally_memory_profile==RALLY_MEMORY_REDUCED && !os_renderer()){
        snprintf(file,sizeof file,"%s/MAP%d.WLB",r->paths.graphics,r->track);
        if(os_exists(file))snprintf(r->paths.materials,sizeof r->paths.materials,"%s/MAP%d.WLB",r->paths.graphics,r->track);
    }
    mlb_load(r->paths.materials);
    if(!g_nmat)return 1;
    if(os_renderer()){
        float quality=os_rally_track_texture_quality(g_rally_memory_profile,r->track);
        for(int i=0;i<g_nmat;i++)g_mat[i].texture_quality=quality;
    }
    static scene world;
    if(scene_load_rally(&world,r->paths.graphics,r->paths.geometry)<=0){host_error("Rally viewer: scene did not load\n",NULL);return 1;}
    g_scene=&world;g_detail=r->level>DETAIL_ULTRA?DETAIL_ULTRA:r->level;
    g_drawdist=DRAWDIST_ORIGINAL;
    int td[11];
    snprintf(file,sizeof file,"build/dec/MAP%d/MAP%dDAT.DTR",r->track,r->track);
    if(!track_data_read(file,td)){host_error("Rally viewer: missing TRACK_DATA\n",NULL);return 1;}
    g_rally_track_far = r->detail==2 ? -td[0] : -(int)(td[0]*.8);
    if(g_detail==DETAIL_ULTRA){g_rally_track_far=(int)(g_rally_track_far*ULTRA_FAR);g_drawdist=g_rally_track_far*1.2f;}
    g_far_z=(float)g_rally_track_far;
    detail_scenery(r->level,r->track);
    g_ground_colour=os_highcolor()?(int)os_pixel565(os_pack565(0xff000000u|(unsigned)(td[1]&255)<<16|(unsigned)(td[2]&255)<<8|(unsigned)(td[3]&255))):td[4]&255;
    s2_blend_make(td+5,td+8);g_have_smg=1;s2_dark_make();
    g_s2_cond=r->condition;g_fade_on=0;
    if(r->condition) {
        snprintf(file,sizeof file,"%s/DEPTH%d.DPT",r->paths.graphics,r->condition==2?2:1);
        FILE*f=os_fopen(file,"rb");size_t wanted=os_highcolor()?sizeof g_dpt:65536;
        g_fade_on=f && fread(g_dpt,1,wanted,f)==wanted;if(f)fclose(f);if(!g_fade_on){host_error("Rally: missing condition depth table\n",NULL);return 1;}
        g_fade_near=r->condition==2?0:6000;g_fade_far=r->condition==2?25000:35000;
        g_ground_colour=r->condition==1?0:os_highcolor()?(int)os_pixel565(0xbdf7):0x13;
    }
    /* STRT3FX 0x38163 packs TRACK_DATA's RGB into the word at 0x81e1c for a
     * day circuit and 0x3819d clears it for the night; fog (0x381ab) leaves
     * it alone. No other instruction writes it, and 0x7b2d1 reads it for the
     * backdrop of the menu rooms too. */
    if(sr_ui && r->condition!=2){
        sr_ui->glide_clear=r->condition?0:os_pack565(0xff000000u|(unsigned)(td[1]&255)<<16|(unsigned)(td[2]&255)<<8|(unsigned)(td[3]&255));
        sr_ui->glide_clear_set=1;
    }
    static path route;
    r->route=&route;
    snprintf(file,sizeof file,"build/dec/MAP%d/MAP%dOPP.SPL",r->track,r->track);
    if(path_build(r->route,file)){host_error("Rally viewer: camera path did not load\n",NULL);return 1;}
    path_drape(r->route);
    /* Some supplied maps have no sky; that is represented by the content. */
    if(r->condition!=2 && os_exists(r->paths.sky) && sky_load(&r->backdrop,r->paths.sky)){host_error("Rally viewer: damaged backdrop\n",NULL);return 1;}
    static mesh vehicle;
    r->vehicle=&vehicle;
    if(!getenv("OS_NOCARS")) {
        snprintf(file,sizeof file,"%s.MLB",r->paths.car);int base=mlb_add(file);
        snprintf(file,sizeof file,"%s.3DX",r->paths.car);
        if(base<0||mesh_load_rally_vehicle(r->vehicle,file)){host_error("Rally viewer: car did not load\n",NULL);return 1;}
        mesh_rebase(r->vehicle,base);
        g_ncar=1;g_car[0]=(scene_object){.m=r->vehicle,.radius=mesh_reach(r->vehicle),.phase=-1};
        g_env_mat=mlb_add(r->paths.environment);
        if(g_env_mat<0){host_error("Rally viewer: reflection library did not load\n",NULL);return 1;}
    }
    r->drive_mode=(!r->shot && !getenv("OS_RALLY_VIEWER")) || getenv("OS_RALLY_RUN")!=NULL;
    r->original_projection = os_renderer() ? RALLY_PROJECT_GLIDE : RALLY_PROJECT_SOFTWARE;
    g_rally_projection_rows=FB_H;g_rally_projection_centre=os_renderer()?260:130*g_s;
    if (r->original_projection) {
        g_focal_x = 256.f * FB_W / 640.f;
        g_focal_y = 256.f * FB_H / 400.f;
    }
    printf("Rally %s: track=%d car=%d geometry=%s colours=%s renderer=%s backend=%s\n",
           r->drive_mode?"driving":"viewer",r->track,r->car+1,r->paths.geometry,os_highcolor()?"65K":"256",os_renderer()?"3Dfx":"software",os_gpu_backend_name(os_backend()));fflush(stdout);
    r->chase=(sr_host_camera){.far_view=1,.view=3,.reflection_rate=.008f};
    if(getenv("OS_RALLY_VIEW")){
        int view=atoi(getenv("OS_RALLY_VIEW"));
        if(view!=2 && view!=4 && view!=6 && view!=3){char why[80];snprintf(why,sizeof why,"Rally: unsupported camera view %d\n",view);host_error(why,NULL);return 1;}
        r->chase.view=view;r->chase.far_view=view==3;
    }
    if(r->drive_mode) {
        if(!sr_load_world(&r->paths)){host_error("Rally: invalid track collision data\n",NULL);return 1;}
        camera start;path_at(r->route,r->at,0,&start);
        if(!g_ncar || !sr_prepare_drive(&r->drive,&r->paths,r->track,r->car,&start)){host_error("Rally: failed to initialize vehicle or terrain parameters\n",NULL);return 1;}
        r->start_drive=r->drive;
        if((getenv("OS_RALLY_RACE") || (!r->shot && !getenv("OS_RALLY_FREE"))) && !sr_host_session(&r->drive,r->track,r->car,&r->paths)){
            const char why[]="Rally race: initialization failed\n";
            if(sr_ui && sr_ui->order.from_menu && sr_ui->order.choice.mode==SR_TIME_ATTACK && sr_ui->dos_ghost.count){
                sr_ui->return_to_garage=1;
                sr_ui->order.from_menu=0;
                fputs(why,stderr);                       /* (back to the garage: nobody has to be told) */
                sr_host_close();glide_close();os_next(1,NULL,NULL);return 0;
            }
            host_error(why,NULL);
            return 1;
        }
        if(sr_session_on) {
            for(int i=1;i<sr_race_session.count;i++) {
                static mesh opponent[SR_ENTRANTS];char name[128];
                snprintf(name,sizeof name,"%s/AUTO%d.MLB",r->paths.cars,sr_entrant_model[i]+1);int base=mlb_add(name);if(base<0)return 1;
                snprintf(name,sizeof name,"%s/AUTO%d.3DX",r->paths.cars,sr_entrant_model[i]+1);if(mesh_load_rally_vehicle(opponent+i,name))return 1;mesh_rebase(opponent+i,base);
                g_car[i]=g_car[0];g_car[i].m=opponent+i;g_car[i].radius=mesh_reach(opponent+i);
            }
            g_ncar=sr_race_session.count;
            if(sr_attack.active){
                static mesh ghost;int model=sr_attack.info.choice.car+1;
                snprintf(file,sizeof file,"%s/AUTO%d.MLB",r->paths.cars,model);int base=mlb_add(file);if(base<0)return 1;
                snprintf(file,sizeof file,"%s/AUTO%d.3DX",r->paths.cars,model);if(mesh_load_rally_vehicle(&ghost,file))return 1;
                mesh_rebase(&ghost,base);
                sr_attack.vehicle=&g_car[g_ncar++];
                *sr_attack.vehicle=g_car[0];
                sr_attack.vehicle->m=&ghost;
                sr_attack.vehicle->radius=mesh_reach(&ghost);
            }
            if(!sr_effects_init(&r->paths))return 1;
            sr_audio_start(r->track);
            if(sr_ui){
                sr_ui->cd_repeat_track=0;
                sr_ui->menu_cd_track=r->demo?3:6;
            }
            if(r->demo){if(sr_ui->order.choice.music)sr_cd_song(2,1);}
            else sr_ui_music_start(r->track);
            sr_load_local_text("build/dec/LOCAL/GAME.TXT",sr_game_text,64);
            if(sr_ui && sr_ui->order.from_menu){
                sr_cd_volume(sr_ui->volume[0]);
            }
            if(!r->demo && !sr_ui_replay_begin(&r->paths,r->track,&sr_race_session)){sr_host_close();if(sr_ui && sr_ui->order.from_menu){sr_ui->order.from_menu=0;sr_ui->order.replay=0;os_next(1,NULL,NULL);return 0;}return 1;}
            g_fnt_file="build/dec/GAME1/GAMEL.FNT";g_spr_file=r->demo?"build/dec/GAME1/ATTRACTL.SPR":"build/dec/GAME1/GAMEL.SPR";hud_load();if(!g_nfont)return 1;
            if(r->demo){
                r->credit_count=sr_load_local_text("build/dec/LOCAL/ATTRACT.TXT",r->credits,160);
                if(g_nspr!=4 || r->credit_count<3 || r->credits[r->credit_count-1][0]!='#')return 1;
                controls_init(NULL);controls_rally_menu_bindings(1);controls_menu_mode(1);controls_start_back(OS_KEY_RETURN,OS_KEY_ESCAPE);
            }
        }
        if(sr_session_on && !sr_host_load_cameras(&r->chase,r->track))return 1;
        if(sr_session_on && sr_ui && sr_ui->order.from_menu && !getenv("OS_RALLY_VIEW")){
            unsigned mode=sr_race_session.mode | (sr_ui->order.replay?0x100u:0);
            const int own=!r->demo && !sr_ui->order.replay,named=own?default_view():0;
            /* (a Time Attack's playback goes on in its race's view, which the profile has unless one was named) */
            int saved=r->ranked_playback?sr_dos_word(sr_ui->dos_replay.header+344+0x178):
                      named?sr_camera_key_view(1u<<(named-1),0,0,0):
                      sr_ui->order.replay && sr_ui->view_named?sr_ui->view:
                                              sr_dos_word(sr_ui->profile.scores.data+0x78);
            r->chase.view=sr_camera_initial_view(mode,saved);
            r->chase.far_view=r->chase.view==3;
            r->chase.trackside.followed=sr_rear_camera.trackside.followed=sr_race_session.own;
            if(own){
                sr_ui->view=r->chase.view;sr_ui->view_named=named!=0;
                if(!named)sr_dos_store(sr_ui->profile.scores.data+0x78,r->chase.view);
            }
            if(r->condition==1 && r->chase.view==1){g_fade_near=0;g_fade_far=27000;}
        }
        sr_easing_coefficients(sr_easing_row(.04f),r->chase.easing);
        sr_host_camera_update(&r->chase,&r->drive,1,sr_race_session.time.step);
        if(r->battle){
            sr_second_camera=(sr_host_camera){.far_view=r->chase.far_view,.view=r->chase.view};
            sr_second_camera.trackside=r->chase.trackside;
            sr_second_camera.trackside.followed=1;
            memcpy(sr_second_camera.easing,r->chase.easing,sizeof r->chase.easing);
            sr_host_camera_update(&sr_second_camera,&sr_race_session.car[1],1,sr_race_session.time.step);
        }
        if(getenv("OS_RALLY_SNAPSHOT")) {
            FILE *snapshot=fopen(getenv("OS_RALLY_SNAPSHOT"),"wb");if(!snapshot)return 1;
            uint32_t size=(uint32_t)sizeof r->drive;
            int ok=fwrite("RALLYR2",1,8,snapshot)==8 && fwrite(&size,4,1,snapshot)==1 && fwrite(&r->drive,sizeof r->drive,1,snapshot)==1;
            if(fclose(snapshot) || !ok)return 1;
        }
        if(getenv("OS_RALLY_WORLDLOG")){sr_world_log=fopen(getenv("OS_RALLY_WORLDLOG"),"w");if(!sr_world_log)return 1;}

        memcpy(r->sr_pose.role,r->drive.model.role,sizeof r->sr_pose.role);g_car[0].pose=&r->sr_pose;
        printf("Rally simulation: native player physics\n");
        if(getenv("OS_RALLY_TRACE")){r->trace=fopen(getenv("OS_RALLY_TRACE"),"w");if(!r->trace)return 1;fprintf(r->trace,"frame,x,height,z,heading,speed,rpm,gear,grounded,collisions\n");}
        if(getenv("OS_RALLY_RUN")) {
            int steps=atoi(getenv("OS_RALLY_RUN"));if(steps<0 || steps>100000)return 1;
            for(int i=0;i<steps;i++) {
                if(!sr_host_tick(&r->drive,&r->chase,1,r->trace,0,0,(i+1u)*4)){if(r->trace)fclose(r->trace);return 1;}
                if(sr_session_on)*r->mesh_phase=sr_mesh_phase(*r->mesh_phase,sr_race_session.time.step);
                if(sr_session_on && getenv("OS_RALLY_UNTIL_FINISH")){int all=1;for(int c=0;c<sr_race_session.count;c++)if(!(sr_race_session.timing[c].flags&1))all=0;if(all)break;}
            }
            if(!sr_host_report())return 1;
            if(sr_session_on)printf("Rally race: frames=%u lap=%d progress=%.5f finished=%u time=%.4f place=%d collisions=%u\n",sr_race_session.frames,sr_race_session.timing[0].laps,sr_race_session.cursor[0].progress,sr_race_session.timing[0].flags,sr_race_session.timing[0].race_time,sr_race_session.place[0],sr_race_session.collisions);
            if(sr_session_on)for(int i=0;i<sr_race_session.count;i++)printf("Rally entrant %d: lap=%d finished=%u frames=%u speed=%.3f\n",i,sr_race_session.timing[i].laps,sr_race_session.timing[i].flags,sr_race_session.car[i].frames,sr_race_session.car[i].body.speed);
            printf("Rally drive: frames=%u position=%d,%d,%d speed=%.3f gear=%d collisions=%d\n",r->drive.frames,r->drive.body.position[0],r->drive.body.position[1],r->drive.body.position[2],r->drive.body.speed,r->drive.engine.gear,r->drive.collisions);
        }
    }
    if(!r->demo && sr_ui && sr_ui->order.from_menu && getenv("OS_RALLY_FAST_RACE")){
        for(unsigned n=0;n<100000;n++){
            if(sr_ui->order.replay && sr_race_session.frames>=sr_public_frames)break;
            if(!sr_host_tick(&r->drive,&r->chase,1,r->trace,4,0,(n+1)*4))return 1;
            *r->mesh_phase=sr_mesh_phase(*r->mesh_phase,sr_race_session.time.step);
            if(sr_ui->order.replay && sr_race_session.frames>=sr_public_frames)break;
            if(r->battle && (sr_race_session.timing[0].flags&sr_race_session.timing[1].flags&1))break;
            int all=1;for(int i=0;i<sr_race_session.count;i++)if(!(sr_race_session.timing[i].flags&1))all=0;
            if(!r->battle && !sr_ui->order.replay && (r->race_capture || r->solo_scores) && (sr_race_session.timing[0].flags&1))break;
            if(!r->battle && !sr_ui->order.replay && all){sr_host_close();glide_close();os_next(1,NULL,NULL);return 0;}
        }if((!sr_ui->order.replay && !(sr_race_session.timing[0].flags&1)) || (r->battle && !(sr_race_session.timing[1].flags&1)))return 1;
    }
    r->chase.trackside.followed=sr_race_session.own;
    r->running=1,r->paused=!r->drive_mode,r->frames=0,r->physics_error=0;r->accumulator=0;
    /* The original race polls its 100 Hz counter once per game frame.
     * Old CSV input traces and non-session terrain previews use 40 ms. */
    r->timed=sr_session_on && !r->shot && !getenv("OS_RALLY_REPLAY") && !getenv("OS_RALLY_RECORD");
    r->last=host_fine(),r->race_ticks=r->window?host_ms()/10:0;r->clock_first=1;
    r->replay_target=sr_race_session.clock;
    /* the beginning is over.  What it found in the player's files is in the kept record from
       here on: a state's race that is begun again takes it from there (engine/flow.h) */
    sr_attack_found();
    os_flow_found();
    os_flow_beginning(0);
    return SR_GO;
}

/* WHERE THE PICTURES ARE NOT AS MANY AS THE RACE'S FRAMES (sr_race_steps; at Frame Rate 60 always)
   each is on the way from the frame before the last to the last: the cameras
   by where they stood before, as sr_scene_camera always could, all else by common/between.h.
   This is how much of the way is done. */
static double sr_race_due(const sr_race *r){return r->steps==HOST_RATE?.01*SR_CLOCK_WAIT:1./r->steps;}
static float sr_race_way(const sr_race *r)
{
    if(r->between && !r->paused)return (float)(r->accumulator/sr_race_due(r));
    return r->shot || r->paused || r->timed?1.f:(float)(r->accumulator/.04);
}

/* a race from the menu, in STARTL's hands: ESC is 0x25621's and nothing else stops the picture */
static int race_from_menu(const sr_race *r)
{
    return sr_session_on && sr_ui && sr_ui->order.from_menu && !r->physics_error;
}

/* ... that is being driven: ESC and Space open the original's pause (STARTL 0x25518).
   In Battle until both players have finished (0x25698) */
static int race_pauses(const sr_race *r)
{
    if(sr_race_session.players)return 0;    /* (0x25640: nor in a race of linked machines: the others drive on) */
    unsigned finished=sr_race_session.timing[0].flags;
    if(r->battle)finished&=sr_race_session.timing[1].flags;
    return race_from_menu(r) && !sr_ui->order.replay && !(finished&1);
}

/* THE LINKED BEGIN TOGETHER (0x26865): each has the circuit read, and the clocks start when the last
   one has */
static int sr_race_link_ready(sr_race *r)
{
    if(!r->started){sr_link_race_begin(&sr_ui->link);r->started=1;}
    sr_link_controls mine;
    sr_host_link_controls(&mine,1);
    if(sr_link_race(&sr_ui->link,SR_LINK_RACE_BEGIN,0x50,&mine)==SR_LINK_WAIT)return SR_PICTURE;
    r->last=host_fine();r->race_ticks=host_ms()/10;r->clock_first=1;
    return SR_GO;
}

/* THE RACE'S FRAMES A SECOND (host/settings.h, rally_physics): 50, 40 or 30, whatever the pictures are; the
   original has one a picture, so these are the cars of a faster or of a slower PC.
   Two have a frame a picture, at most 50 a second, as in the original: a replay, which is no race to be
   driven -- its frames have the length they were recorded with -- and the attract race.
   Linked machines follow the one that started the game.  At Frame Rate 30 they have a frame a picture: each
   frame needs the others' word, which comes once a picture. */
static int sr_race_steps(const sr_race *r)
{
    const int rate=host_frame_rate_now(),slow=rate==HOST_RATE_SLOW;
    if(r->demo || (sr_ui && sr_ui->order.replay) || (slow && sr_race_session.players))return slow?rate:HOST_RATE;
    return sr_race_session.players?sr_ui->link.physics:rally_physics();
}

/* ... how many ticks the next of them has: at 40 and at 30 the clock of 1/100 s is read that often, so that two
   frames have five ticks, or three ten.  The first after the clock was set has a tick less, which was the first
   frame's (clock_first) */
static unsigned sr_race_share(sr_race *r)
{
    if(r->steps==HOST_RATE)return SR_CLOCK_WAIT;
    const unsigned n=r->shares++,steps=(unsigned)r->steps;
    return (n+1)*100/steps-(n?n*100/steps:1);
}

/* the next frame of a picture that has several (Frame Rate 30) */
static void sr_race_next(sr_race *r)
{
    r->more--;
    r->ticks=sr_race_share(r);
    r->race_ticks+=r->ticks;
}

/* the car in slot 0 where its frame left it; the others are put there by sr_effects_show */
static void sr_race_put_car(sr_race *r,float alpha)
{
    const sr_drive *first=sr_race_session.own?&sr_race_session.car[0]:&r->drive;
    sr_scene_actor(&g_car[0],first,alpha);
    g_car[0].phase=(int)first->shown_look;
    sr_scene_car_pose(&r->sr_pose,first);
}

/* A TURN, first piece: the clock */
static int sr_race_time(sr_race *r)
{
    r->ticks=0;
    r->resumed=0;
    r->draw_time=(sr_clock_sample){0};
    uint64_t previous_race_ticks=r->race_ticks,fine=0;
    r->between=r->timed && r->window && !r->demo_script && !r->capture_headless;
    r->steps=sr_race_steps(r);
    r->between=r->between && r->steps!=host_frame_rate_now();
    r->more=0;
    if(r->between){
        /* a picture each time -- at 50 one each two ticks, which nobody else waits for (host/sdl/window.c) --
           and a frame of the game when its time has passed */
        if(!r->clock_first && host_frame_rate_now()==HOST_RATE)
            while(host_ms()/10<r->picture_at+SR_CLOCK_WAIT)host_wait(1);
        if(r->clock_first){                     /* (the first frame's one tick: sr_clock_wait) */
            while(host_ms()/10<=r->race_ticks)host_wait(1);
            r->ticks=1;r->shares=0;
        }
        fine=host_fine();
        if(!r->clock_first)r->accumulator+=(double)(fine-r->last)/host_fine_rate();
        int frames=0;
        for(const double due=sr_race_due(r);r->accumulator>=due;r->accumulator-=due)frames++;
        /* at Frame Rate 30 a picture has two frames, or one; a picture that comes late has a long one, as in the original */
        if(frames>1 && frames<=4 && host_frame_rate_now()==HOST_RATE_SLOW && !r->paused)r->more=frames-1,frames=1;
        for(;frames;frames--)r->ticks+=sr_race_share(r);
        r->race_ticks+=r->ticks;
        r->picture_at=host_ms()/10;
        r->clock_first=0;
    }else if(r->timed){
        uint64_t now=r->race_ticks+4;
        r->accumulator=0;
        between_cut();
        if(r->capture_headless && getenv("OS_RALLY_CAPTURE_BATCH"))now+=4;
        else if(!r->demo_script && !r->capture_headless && r->window){
            while((now=host_ms()/10)<r->race_ticks+sr_clock_wait(r->clock_first))host_wait(1);
        }
        r->clock_first=0;
        uint64_t delta=now-r->race_ticks;
        r->ticks=delta>UINT32_MAX?UINT32_MAX:(unsigned)delta;
        r->race_ticks=now;
    }
    else r->race_ticks=r->window?host_ms()/10:r->race_ticks+4;
    if(sr_session_on && sr_ui){
        int synthetic=!r->window || r->demo_script || r->capture_headless;
        uint32_t delta=(uint32_t)(r->race_ticks-previous_race_ticks);
        sr_cd_poll(synthetic?sr_ui->cd_clock+delta:(uint32_t)r->race_ticks);
    }
    const int frame=!r->between || r->ticks;        /* a frame of the game in this turn, not only a picture */
    if(r->demo && frame)r->attract_step=sr_race_clock(r->attract_step,r->timed?r->ticks:4).step;
    if(!r->between)fine=host_fine();
    r->dt=(float)((double)(fine-r->last)/host_fine_rate());r->last=fine;
    if(r->dt>.1f)r->dt=.1f;
    if(r->capture_headless || (!r->window && getenv("OS_RALLY_FAST_RACE")))r->dt=r->capture_dt;
    return SR_GO;
}

/* ... the linked machines' turn at a frame (0x23d5c): everyone's controls, and the first one's clock.
   The race is left when the others know it (0x239cb). */
static int sr_race_link_leaves(const sr_link *l){return l->now[l->me].tag==SR_LINK_RACE_END;}
static int sr_race_meet(sr_race *r)
{
    r->lasted=r->ticks;
    if(!sr_race_session.players || (r->between && !r->ticks) || r->physics_error)return SR_GO;
    sr_link *l=&sr_ui->link;
    sr_link_controls mine;
    sr_host_link_controls(&mine,r->ticks);
    if(sr_link_race(l,r->leaving?SR_LINK_RACE_END:SR_LINK_RACE_FRAME,8,&mine)==SR_LINK_WAIT)return SR_PICTURE;
    const sr_race_car *cars=sr_race_session.timing;
    const int leaves=sr_race_link_leaves(l);
    if(l->championship && (leaves || (l->league.over && l->gone)))sr_link_league_places(l,sr_race_session.place);
    if(leaves){
        /* the standings, for one who came in and is not the last there (0x38bfa, 0x38df2) */
        unsigned left=0;
        for(int i=0;i<l->players;i++)if((cars[i].flags&(2|SR_CAR_LEFT))==SR_CAR_LEFT)left|=1u<<i;
        const int standings=l->championship && cars[l->me].flags&2 && sr_link_league_result(l,sr_race_session.count,left);
        if(!standings)sr_link_leave(l);
        sr_ui->return_to_multiplayer=!standings;
        sr_ui->result=standings;sr_ui->order.from_menu=0;
        os_next(1,NULL,NULL);
        return SR_END;
    }
    r->ticks=sr_link_ticks(l);
    return SR_GO;
}

/* THE NEXT FRAME'S WORD GOES OUT AS SOON AS THIS ONE IS DRIVEN, a picture before it is due: the way
   to the others then costs the race only what is longer than a picture (on a wireless network, 5 ms,
   a third of the pictures was lost without it, as the machines' pictures happened to fall).  The original
   sends it when the frame begins: without this call, with the fixes off, sr_race_meet does.  The time it carries is the last frame's,
   so none is lost.  As Screamer 2's (s2_race_turn, `ahead`). */
static void sr_race_say(sr_race *r)
{
    if(!sr_race_session.players || !sr_ui->link.fixes || (r->between && !r->ticks) || r->physics_error)return;
    sr_link_controls mine;
    sr_host_link_controls(&mine,r->lasted);
    sr_link_race_say(&sr_ui->link,r->leaving?SR_LINK_RACE_END:SR_LINK_RACE_FRAME,&mine);
}

/* ... and the keys, the race moved on by what the clock says, and the scene drawn.  It ends where
   the indexed attract race blanks the screen before its emblem. */
static int sr_race_turn(sr_race *r)
{
    const int frame=!r->between || r->ticks,own=sr_race_session.own;
    const sr_clock_sample before=r->draw_time;      /* the picture's frames before this one (sr_race_next) */
    r->draw_time=(sr_clock_sample){0};
    if(r->demo_script){
        char ch=r->demo_script[sr_ui->script_at];
        if(!ch)return SR_END;
        sr_ui->script_at++;
        r->skip_demo=ch=='E' || ch=='X';
        r->dt=.04f;
    }
    if(!r->shot) {
        if(r->battle && !r->battle_result_input && (sr_race_session.timing[0].flags&sr_race_session.timing[1].flags&1)){
            r->battle_result_input=1;controls_rally_menu_bindings(2);controls_menu_mode(1);controls_start_back(OS_KEY_RETURN,OS_KEY_ESCAPE);
            if(getenv("OS_RALLY_NAME_TRACE"))
                printf("Rally Battle finish: entrants=%d places=%d,%d seconds=%.2f,%.2f frames=%u views=%d,%d targets=%d,%d\n",
                       sr_race_session.count,sr_race_session.place[0],sr_race_session.place[1],
                       sr_race_session.timing[0].race_time,sr_race_session.timing[1].race_time,
                       sr_race_session.frames,r->chase.view,sr_second_camera.view,
                       r->chase.trackside.followed,sr_second_camera.trackside.followed);
        }
        int solo_result=r->solo_scores && sr_ui->reported && !sr_ui->order.replay && sr_solo_finish_time>=4.f;
        if(solo_result && !sr_ui->score_ready){
            sr_ui_race_score(&sr_race_session);
            if(getenv("OS_RALLY_NAME_TRACE"))
                printf("Rally result table: frame=%u mode=%d\n",sr_race_session.frames,sr_ui->order.choice.mode);
        }
        if(solo_result && !r->battle_result_input){
            r->battle_result_input=1;controls_rally_menu_bindings(2);controls_menu_mode(1);controls_start_back(OS_KEY_RETURN,OS_KEY_ESCAPE);
        }
        const char *script=getenv("OS_RALLY_MENU_SCRIPT");
        int queued=script && script[sr_ui->script_at];
        if(r->battle_result_input && queued){
            char ch=script[sr_ui->script_at];
            if(ch=='|')ch='E';else sr_ui->script_at++;          /* (sr_menu_keys) */
            int key=ch=='L'?OS_KEY_LEFT:ch=='R'?OS_KEY_RIGHT:ch=='E'?OS_KEY_RETURN:0;
            if(ch=='Q'){r->running=0;return SR_END;}
            if(key)host_post_key(key);
        }
        if(r->race_keys){
            char ch=*r->race_keys++;
            if(!ch)r->race_keys=NULL;
            int key=ch=='X'?OS_KEY_ESCAPE:ch=='U'?OS_KEY_UP:ch=='D'?OS_KEY_DOWN:
                            ch=='L'?OS_KEY_LEFT:ch=='R'?OS_KEY_RIGHT:
                            ch=='E'?OS_KEY_RETURN:ch=='T'?OS_KEY_F11:
                            (ch>='1' && ch<='9')?OS_KEY_F1+ch-'1':0;
            if(key)host_post_key(key);
        }
        unsigned camera_keys=0;
        int cycle_camera=0 /* a bit a player */,mirror_press=0,follow_press=0;
        os_event ev;
        int sample_navigation=(r->demo && !r->demo_script) || (r->battle_result_input && !queued);
        /* (START pauses a race and resumes it; BACK does nothing in one, as in Screamer 2) */
        if(!r->demo && !r->pause_screen.active && !r->battle_result_input)
            controls_start_back(OS_KEY_SPACE,race_pauses(r)?0:OS_KEY_ESCAPE);          /* (a replay's way out) */
        for(;;) {
            int key;
            if(host_poll_all(&ev)){
                if(ev.type==OS_EVENT_QUIT)r->running=0;
                held_key_event(&r->pause_screen.held,&ev);
                if(ev.type!=OS_EVENT_KEY_DOWN || ev.repeat)continue;     /* (the CD player repeats by itself) */
                key=ev.key;
                if(sample_navigation && key!=OS_KEY_F12)key=controls_rally_menu_key(&g_player[0],key,r->demo);
            }else{
                if(!sample_navigation)break;
                sample_navigation=0;
                key=controls_rally_menu_key(&g_player[0],0,r->demo);
                if(!key)break;
                ev=(os_event){0};
            }
            if(r->battle_result_input && key!=OS_KEY_F11 && key!=OS_KEY_F12){
                unsigned event=key==OS_KEY_LEFT?4:key==OS_KEY_RIGHT?8:
                               (key==OS_KEY_RETURN || key==OS_KEY_KP_ENTER)?16:0;
                int before=sr_battle_choice;
                int has_replay=solo_result && r->arcade && sr_ui->score_replay;
                int flags=0,play_replay=0;
                if(r->championship && sr_race_session.players)flags=event==16 && !(sr_ui->link.league.wait>0.f)?3:0;
                else if(r->championship && solo_result){
                    if(event==4)sr_battle_choice=0;
                    if(event==8 && sr_ui->score_replay)sr_battle_choice=1;
                    if(event==16){
                        play_replay=sr_ui->score_replay && !sr_battle_choice;
                        flags=play_replay?1:3;
                    }
                }else if(has_replay){
                    if(event==4 && sr_battle_choice>0)sr_battle_choice--;
                    if(event==8 && sr_battle_choice<2)sr_battle_choice++;
                    if(event==16){
                        flags=sr_battle_choice==2?3:1;
                        play_replay=sr_battle_choice==0;
                    }
                }else if(sr_race_session.players)flags=event==16?3:0;      /* (ESCI alone) */
                else flags=sr_battle_result_event(&sr_battle_choice,event);
                if(sr_battle_choice!=before){
                    sr_battle_blink_origin=(uint32_t)host_ms()-320;
                    controls_rally_consume(key);
                }
                if(flags){
                    if(solo_result)sr_ui_save_attack(&sr_race_session);
                    if(getenv("OS_RALLY_NAME_TRACE"))printf("Rally %s result: exit_flags=%d\n",r->arcade?"Arcade":r->championship?"Championship":solo_result?"Time Attack":"Battle",flags);
                    if(r->championship && !sr_ui->champ_saved){
                        sr_champ_standings live=sr_champ_live_table(&sr_race_session);
                        sr_ui->champ_table.count=live.count;
                        for(int i=0;i<live.count;i++){
                            int rank=live.drivers[i].rank;
                            sr_ui->places[i]=rank;
                            sr_ui->times[i]=live.drivers[i].time;
                            sr_ui->champ_table.drivers[rank-1]=live.drivers[i];
                        }
                        sr_ui->champ_saved=1;
                    }
                    if(sr_race_session.players){r->leaving=1;continue;}
                    if(play_replay){
                        sr_ui->replay_from_score=1;
                        sr_ui_launch(sr_ui->order.choice,1);
                    }else if(r->championship){
                        sr_ui->champ_status=sr_championship_result(&sr_ui->profile,sr_ui->places);
                        if(!sr_ui_save())snprintf(sr_ui->message,sizeof sr_ui->message,"%s",os_own_text_of(OS_TEXT_NOT_SAVED));
                        if(getenv("OS_RALLY_NAME_TRACE"))printf("Rally league: championship=%d round=%d\n",
                            sr_ui->champ_status,sr_ui->profile.championship.round);
                        sr_ui->result=1;sr_ui->order.from_menu=0;os_next(1,NULL,NULL);
                    }else if(flags==1)sr_ui_launch(sr_ui->order.choice,0);
                    else{
                        sr_ui->return_to_multiplayer=r->battle;
                        sr_ui->return_to_garage=solo_result && !r->arcade;
                        sr_ui->return_to_circuit=r->arcade;
                        sr_ui->result=0;sr_ui->order.from_menu=0;
                        os_next(1,NULL,NULL);
                    }
                    r->running=0;break;
                }
                continue;
            }
            if(r->demo && key!=OS_KEY_F11 && key!=OS_KEY_F12){
                if(key==OS_KEY_RETURN || key==OS_KEY_KP_ENTER || key==OS_KEY_ESCAPE)r->skip_demo=1;
                continue;
            }
            if(r->pause_screen.active && key!=OS_KEY_F11 && key!=OS_KEY_F12){
                int was_player=r->pause_screen.player;
                int action=sr_pause_input(&r->pause_screen,key,(uint32_t)r->race_ticks,sr_ui->volume);
                if(!was_player && r->pause_screen.player)r->effect_origin=(uint32_t)r->race_ticks;
                if(!r->pause_screen.active){
                    if(r->pause_screen.player){
                        sr_dos_store(sr_ui->profile.scores.data+0x6c,sr_ui->volume[0]);
                        sr_dos_store(sr_ui->profile.scores.data+0x74,sr_ui->volume[1]);
                        sr_ui->unsaved=1;
                    }
                    controls_menu_mode(0);controls_start_back(OS_KEY_SPACE,OS_KEY_ESCAPE);
                    int target=sr_ui->volume[1];
                    sr_set_fx_master(sr_master_step(sr_fx_master,target,target));
                    r->paused=0;r->resumed=1;
                }
                if(action==SR_RESTART || action==SR_LEAVE){
                    if(action==SR_RESTART)sr_ui_launch(sr_ui->order.choice,0);
                    else{
                        if(r->championship)sr_ui_leave_championship(&sr_race_session);
                        sr_ui->return_to_multiplayer=r->battle;
                        sr_ui->return_to_circuit=!r->battle && sr_ui->order.choice.mode==SR_ARCADE;
                        sr_ui->order.from_menu=0;sr_ui->order.replay=0;os_next(1,NULL,NULL);
                    }
                    r->running=0;break;
                }
                continue;
            }
            if((key==OS_KEY_ESCAPE || key==OS_KEY_SPACE) && race_pauses(r)){
                sr_pause_begin(&r->pause_screen,sr_ui->order.choice.mode==SR_CHAMPIONSHIP,(uint32_t)r->race_ticks);
                controls_menu_mode(1);controls_start_back(OS_KEY_PAUSE,OS_KEY_ESCAPE);
                r->paused=1;continue;
            }
            if(sr_race_session.players && (key==OS_KEY_ESCAPE || key==OS_KEY_SPACE || key=='r')){
                /* 0x25640: out at once, unless the car is in already */
                if(key==OS_KEY_ESCAPE && !(sr_race_session.timing[own].flags&1))r->leaving=1;
                continue;
            }
            if((key==OS_KEY_ESCAPE || key==OS_KEY_SPACE) && race_from_menu(r)){
                if(key==OS_KEY_SPACE || !sr_ui->order.replay)continue;      /* (the race over, or no key of a replay's) */
                if(sr_ui->replay_from_score){                               /* 0x256e9: the player done, the board again */
                    sr_race_session.timing[0].flags|=3;
                    sr_ui->order.replay=0;sr_ui->replay_from_score=0;
                    sr_solo_finish_time=4.f;
                    continue;
                }
            }
            if(key==OS_KEY_ESCAPE){r->running=0;if(sr_ui && sr_ui->order.from_menu){sr_ui->order.from_menu=0;sr_ui->order.replay=0;os_next(1,NULL,NULL);}}
            if(key==OS_KEY_SPACE){r->paused=!r->paused;if(sr_ui && sr_ui->order.from_menu)snd_cd_pause(r->paused);if(sr_session_on)sr_audio_pause(r->paused);}
            if(key=='r' && r->drive_mode && sr_ui && sr_ui->order.from_menu && !sr_ui->order.replay){sr_ui_launch(sr_ui->order.choice,0);sr_host_close();glide_close();return 0;}
            if(key=='r' && r->drive_mode && !(sr_ui && sr_ui->order.from_menu)){r->drive=r->start_drive;memset(r->slide,0,sizeof r->slide);if(sr_session_on){sr_host_close();if(!sr_host_session(&r->drive,r->track,r->car,&r->paths))return 1;for(int i=0;i<SR_ENTRANTS;i++)snd_stop(sr_engine_voice[i]);snd_close();sr_audio_start(r->track);}sr_host_camera_update(&r->chase,&r->drive,1,sr_race_session.time.step);r->physics_error=0;r->paused=0;r->accumulator=0;}
            if(key=='a')r->orbit-=.25f;if(key=='d')r->orbit+=.25f;
            if(key=='w')r->eye+=150;if(key=='s')r->eye-=150;
            if(r->eye<150)r->eye=150;
            if(key>=OS_KEY_F1 && key<=OS_KEY_F10)camera_keys|=1u<<(key-OS_KEY_F1);
            if(key=='c' || key==OS_KEY_VIEW_1)cycle_camera|=1;
            if(key==OS_KEY_VIEW_2)cycle_camera|=2;
            if(key=='m')mirror_press=1;
            if(key==OS_KEY_F11){
                if(sr_ui && sr_ui->order.replay && !ev.gui)follow_press=1;
                else if(r->window)host_full_screen();
            }
            if(key==OS_KEY_F12){char name[64];snprintf(name,sizeof name,"rally_viewer_%03d.ppm",r->frames);write_ppm(name);}
            if(!(sr_ui && sr_ui->order.from_menu) && (key==OS_KEY_PAGEUP||key==OS_KEY_PAGEDOWN||(key=='c' && !r->drive_mode) || (sr_session_on && (key=='n' || key=='l')))) {
                if(key=='n'){char value[8];snprintf(value,sizeof value,"%d",(r->condition+1)%3);setenv("OS_COND",value,1);}
                if(key=='l'){int laps=sr_race_session.rules.target_laps;setenv("OS_RALLY_LAPS",laps==1?"3":laps==3?"5":"1",1);}
                int next=key==OS_KEY_PAGEUP?(r->track+5)%7+1:key==OS_KEY_PAGEDOWN?r->track%7+1:r->track;
                char dir[32],num[8],model[8];snprintf(dir,sizeof dir,"build/dec/MAP%d",next);snprintf(num,sizeof num,"%d",next);
                snprintf(model,sizeof model,"%d",key=='c'?(r->car+1)%5:r->car);setenv("OS_CAR",model,1);
                res_started();sr_host_close();glide_close();os_next(3,dir,num);return 0;
            }
        }
        if(!r->running)return SR_END;
        if(r->drive_mode && !r->paused && !r->demo && !r->pause_screen.active && !r->battle_result_input){
            if(!(sr_race_session.mode&0x180) && !(sr_ui && sr_ui->order.replay)){
                int down=host_key_held('m') || mirror_press;
                if(down && !r->mirror_held){
                    sr_mirror_on^=1;
                    if(sr_mirror_on)sr_host_camera_update(&sr_rear_camera,&r->drive,1,sr_race_session.time.step);
                }
                r->mirror_held=down;
            }
            for(int i=0;i<10;i++)
                if(host_key_held(OS_KEY_F1+i))camera_keys|=1u<<i;
            unsigned camera_mode=sr_race_session.mode;
            if(sr_ui && sr_ui->order.replay)camera_mode|=0x100;
            /* STARTL 0x255bd: F11 reattaches the replay camera to the
             * next entrant and invalidates its roadside row. */
            int follow_down=host_key_held(OS_KEY_F11) && !host_gui_held();
            if((follow_press || (follow_down && !r->follow_held)) && sr_session_on){
                int next=sr_camera_replay_target(camera_mode,sr_race_session.timing[0].flags,
                                                    r->chase.trackside.followed,sr_race_session.count);
                if(next>=0){r->chase.trackside.followed=next;r->chase.trackside.index=-1;}
            }
            r->follow_held=follow_down;
            for(int player=0;player<(r->battle?2:1);player++){
                sr_host_camera *camera_state=player?&sr_second_camera:&r->chase;
                unsigned flags=sr_session_on?sr_race_session.timing[own+player].flags:0;
                int view=sr_camera_key_view(camera_keys,player,camera_mode,flags);
                if((cycle_camera>>player&1) && !camera_keys && !(flags&2)){
                    const int views[]={2,4,6,3};
                    int i=0;
                    while(i<3 && views[i]!=camera_state->view)i++;
                    view=views[(i+1)%4];
                }
                if(!view || view==camera_state->view)continue;
                camera_state->view=view;
                camera_state->far_view=view==3;
                if(!player && sr_ui && sr_ui->order.from_menu && !sr_ui->order.replay && view!=1){
                    sr_ui->view=view;
                    if(!sr_ui->view_named){sr_dos_store(sr_ui->profile.scores.data+0x78,view);sr_ui->unsaved=1;}
                }
                camera_state->trackside.index=-1;
                if(r->condition==1){g_fade_near=view==1?0:6000;g_fade_far=view==1?27000:35000;}
                if(r->timed)camera_state->snap_pending=1;
                else sr_host_camera_update(camera_state,player?&sr_race_session.car[player]:&r->drive,1,sr_race_session.time.step);
            }
        }
        if(!r->drive_mode) {
            r->at+=(host_key_held(OS_KEY_RIGHT)-host_key_held(OS_KEY_LEFT))*40.f*r->dt;
            if(!r->paused)r->at+=30.f*r->dt;
        } else if(!r->paused && !r->resumed && frame) {
            if(r->between){
                sr_effects_show(1.f);           /* (after a state was read the smoke is still another picture's) */
                between_keep(NULL,0);
            }
            int replay=sr_ui && sr_ui->order.replay;
            if(r->timed && replay){
                /* STARTL 0x24052 compares the two published float
                 * clocks before fetching, even if the next sample overshoots. */
                sr_clock_sample presentation=sr_race_clock(r->replay_step,r->ticks);
                r->replay_step=presentation.step;
                r->replay_target+=presentation.elapsed;
                r->draw_time=presentation;
                *r->mesh_phase=sr_mesh_phase(*r->mesh_phase,presentation.step);
                while(sr_race_session.clock<r->replay_target && sr_race_session.frames<sr_public_frames){
                    if(!sr_host_tick(&r->drive,&r->chase,0,r->trace,0,r->timed,(uint32_t)r->race_ticks-r->effect_origin)){r->physics_error=1;r->paused=1;break;}
                }
                float fraction=sr_replay_fraction(r->replay_target,sr_race_session.clock,sr_race_session.time.elapsed);
                for(int i=0;i<sr_race_session.count;i++)sr_drive_publish_pose(sr_race_session.car+i,fraction);
                r->drive=sr_race_session.car[0];
            }else if(r->timed){
                /* A capture may batch two original game frames per draw. */
                int batch=r->capture_headless && getenv("OS_RALLY_CAPTURE_BATCH")?2:1;
                for(int i=0;i<batch;i++){
                    if(!sr_host_tick(&r->drive,&r->chase,0,r->trace,r->ticks/batch,r->timed,(uint32_t)(r->race_ticks-(batch-1-i)*(r->ticks/batch))-r->effect_origin)){r->physics_error=1;r->paused=1;break;}
                    *r->mesh_phase=sr_mesh_phase(*r->mesh_phase,sr_race_session.time.step);
                    r->draw_time.elapsed+=sr_race_session.time.elapsed;
                    r->draw_time.step+=sr_race_session.time.step;
                }
            }else{
                r->accumulator+=r->dt;
                while(r->accumulator>=.04){
                    if(replay && sr_race_session.frames==sr_public_frames){r->accumulator=0;break;}
                    if(!sr_host_tick(&r->drive,&r->chase,0,r->trace,0,r->timed,(uint32_t)r->race_ticks-r->effect_origin)){r->physics_error=1;r->paused=1;r->accumulator=0;break;}
                    if(sr_session_on)*r->mesh_phase=sr_mesh_phase(*r->mesh_phase,.04f);
                    r->accumulator-=.04;
                }
            }
        }
    }
    if(sr_race_session.players && frame && sr_ui->link.championship){
        unsigned finished=0,gone=0;
        for(int i=0;i<sr_race_session.players;i++){
            if(sr_race_session.timing[i].flags&2)finished|=1u<<i;
            if(sr_race_session.timing[i].flags&SR_CAR_LEFT)gone|=1u<<i;
        }
        if(sr_link_league_frame(&sr_ui->link,finished,gone,sr_race_session.time.step))r->leaving=1;
    }
    sr_race_say(r);
    if(!r->demo && !r->battle && sr_ui && sr_ui->order.from_menu && sr_session_on){
        int all=1;for(int i=0;i<sr_race_session.count;i++)if(!(sr_race_session.timing[i].flags&1))all=0;
        if(sr_ui->order.replay && sr_race_session.frames==sr_public_frames){
            int restore_board=sr_ui->replay_from_score;
            sr_ui_finish(&sr_race_session);
            if(restore_board){
                sr_ui->replay_from_score=0;sr_ui->order.from_menu=1;
                sr_solo_finish_time=4.f;
            }else{
                if(r->trace)fclose(r->trace);
                sr_host_close();glide_close();os_next(1,NULL,NULL);return 0;
            }
        }else if(!sr_ui->order.replay && !r->solo_scores && all && sr_solo_finish_time>=4.f){
            if(r->trace)fclose(r->trace);
            sr_host_close();glide_close();os_next(1,NULL,NULL);return 0;
        }
    }
    /* STARTL 0x23c96 consumes the replay records before 0x23d24
     * dispatches the camera once for each viewport actually drawn.
     * The first draw after F4 uses the snapped, still signed angles. */
    if(r->timed && frame && !r->paused && !r->resumed && !r->pause_screen.active){
        for(int player=0;player<1+r->battle;player++){
            sr_host_camera *view=player?&sr_second_camera:&r->chase;
            sr_host_camera_update(view,player?&sr_race_session.car[player]:&r->drive,view->snap_pending,r->draw_time.step);
            view->snap_pending=0;
        }
        if(sr_mirror_on && !r->battle)sr_host_camera_update(&sr_rear_camera,&r->drive,0,r->draw_time.step);
    }
    r->draw_time.elapsed+=before.elapsed;r->draw_time.step+=before.step;
    if(r->more){                                /* (the next frame's pictures begin from where the cars are after this one) */
        if(r->drive_mode)sr_race_put_car(r,1.f);
        sr_race_next(r);
        return SR_FRAME;
    }
    camera point;path_at(r->route,r->at,0,&point);
    if(g_ncar && !r->drive_mode) {
        scene_object *o=&g_car[0];o->x=point.x;o->y=point.y;o->z=point.z;
        o->yaw=point.yaw+(float)M_PI*.5f;
        float z,pitch,roll;
        if(car_ground(r->vehicle,o->x,o->y,o->z,o->yaw,&z,&pitch,&roll)){o->z=z;o->pitch=pitch;o->roll=roll;}
    }
    camera cam=point;
    cam.x-=cosf(point.yaw+r->orbit)*2500.f;cam.y-=sinf(point.yaw+r->orbit)*2500.f;cam.z+=r->eye;
    cam.yaw=point.yaw+r->orbit;cam.pitch=-atan2f(r->eye-250.f,2500.f);cam.roll=0;
    if(r->drive_mode) {
        scene_object *o=&g_car[0];
        float alpha=r->shot || r->paused || r->timed?1.f:(float)(r->accumulator/.04);
        sr_race_put_car(r,alpha);
        cam=sr_scene_camera(&r->chase,sr_race_way(r));
        /* Developer capture of the real session from a repeatable orbit;
         * presentation only, also useful when checking particle occlusion. */
        if(getenv("OS_RALLY_SHOT_CAMERA")) {
            float yaw=0,height=1000,distance=3000;
            sscanf(getenv("OS_RALLY_SHOT_CAMERA"),"%f,%f,%f",&yaw,&height,&distance);
            if(!isfinite(yaw) || !isfinite(height) || !isfinite(distance) || distance<100 || distance>100000)return 1;
            float heading=o->yaw+yaw;
            cam.x=o->x-sinf(heading)*distance;cam.y=o->y+cosf(heading)*distance;cam.z=o->z+height;
            cam.yaw=heading-1.57079637f;cam.pitch=atan2f(o->z+180.f-cam.z,distance);
        }
    }
    if(getenv("OS_OVERHEAD")){cam.x=point.x;cam.y=point.y;cam.z=point.z+(float)atof(getenv("OS_OVERHEAD"));cam.pitch=-1.5f;}
    /* one clock for the moving models and the textures of several frames (STARTL 0x3e5ea, read by 0x76ce9) */
    float phase=*r->mesh_phase;
    if(r->between){
        phase-=.3f*(sr_ui && sr_ui->order.replay?r->replay_step:sr_race_session.time.step)*(1.f-sr_race_way(r));
        if(phase<0.f)phase+=1.f;
    }
    g_anim_clock=sr_session_on?(int)((double)phase*65535.):r->shot?0:(int)((uint32_t)host_ms()%3333u)*65535/3333;
    mesh_animate_all(g_anim_clock);
    if(sr_session_on)sr_effects_show(r->shot || r->paused || r->timed?1.f:(float)(r->accumulator/.04));
    if(r->drive_mode){
        int actors=sr_session_on?sr_race_session.count+sr_attack.active:1;
        for(int i=0;i<actors;i++){
            r->slide[i].rate=r->chase.reflection_rate;
            g_car[i].rally_reflection=r->slide+i;
        }
    }
    if(r->between && !r->paused)between_show(sr_race_way(r));
    g_rally_race_projection = r->original_projection;
    g_hide=r->drive_mode && (r->between?r->chase.previous_view:r->chase.view)==2 && !getenv("OS_RALLY_SHOT_CAMERA")?g_car+r->chase.trackside.followed:NULL;
    if(r->battle){
        camera views[2]={cam,sr_scene_camera(&sr_second_camera,sr_race_way(r))};
        sr_battle_render_views(views,&r->backdrop,r->chase.view,sr_second_camera.view);
    }else if(!r->demo || r->attract.stage>=3){
        render_frame(&cam,&r->backdrop);
        if(sr_session_on && r->drive_mode)sr_leader_mark(&sr_race_session,r->chase.trackside.followed);
    }
    if(sr_mirror_on && !r->battle && r->chase.view!=1){
        camera rear=sr_scene_camera(&sr_rear_camera,sr_race_way(r));
        sr_render_mirror(&rear,&r->backdrop);
    }
    if(!r->battle)picture_turn(sr_turns&0x10,sr_turns&0x20);
    between_back();
    g_hide=NULL;
    g_rally_race_projection = RALLY_PROJECT_OFF;
    r->demo_done=0;
    if(r->demo){
        int before=r->attract.stage;
        r->overlay=sr_attract_step(&r->attract,frame?r->attract_step:0.f,r->skip_demo,r->credits,r->credit_count);

        if(getenv("OS_RALLY_ATTRACT_TRACE") && (before!=r->attract.stage || r->overlay.finish || r->skip_demo)){
            printf("Rally attract: track=%d frame=%d stage=%d->%d sprite=%d skip=%d end=%d entrants=%d mode=%x\n",
                   r->track,r->frames,before,r->attract.stage,r->overlay.sprite,r->skip_demo,r->overlay.finish,
                   sr_race_session.count,sr_race_session.mode);fflush(stdout);
        }
        if (r->overlay.finish && !os_highcolor() && sr_attract_blank(r->window,"before-emblem"))
            return SR_PICTURE;
    }
    return SR_GO;
}

/* second piece: what lies over the scene (the attract race's emblems and credits, or the race
   screen, the pause), and the picture handed over */
static int sr_race_overlay(sr_race *r)
{
    if(r->demo){
        sr_attract_draw(&r->overlay,r->credits);
        const char *captures=getenv("OS_RALLY_ATTRACT_CAPTURES");
        if(captures && (r->overlay.finish || (r->demo_script && r->demo_script[sr_ui->script_at-1]=='P'))){
            char path[1200];snprintf(path,sizeof path,"%s/map%d-%05d-sprite%d.ppm",captures,r->track,r->frames,r->overlay.sprite);
            write_ppm(path);
        }
        r->skip_demo=0;
        r->demo_done=r->overlay.finish;
    }else if(sr_session_on){
        if(!r->timed)r->draw_time=(sr_clock_sample){r->dt,r->dt};
        if(r->paused)r->draw_time=(sr_clock_sample){0};
        /* The three solo result tables enter the master ramp after the
         * finish banner. Battle waits for both local finish flags. */
        if(!r->paused && !r->physics_error){
            unsigned finished=sr_race_session.timing[sr_race_session.own].flags&1;
            if(r->battle)finished&=sr_race_session.timing[1].flags;
            if(finished && (r->battle || sr_solo_finish_time>=4.f)){
                int before=sr_fx_master;
                sr_set_fx_master(sr_result_master(before,r->draw_time.step));
                if(before!=sr_fx_master && getenv("OS_RALLY_RESULT_MIX_TRACE"))
                    printf("Rally result FX: %d %a %d\n",before,r->draw_time.step,sr_fx_master);
            }
        }
        sr_present_hud(r->chase.view,r->chase.trackside.followed,r->chase.easing[50],r->draw_time,r->paused && !r->pause_screen.active,r->physics_error,r->pause_screen.active);
    }
    if(r->pause_screen.active){
        if(!r->pause_screen.player && (!r->between || r->ticks)){
            int amount=(int)(32767.*sr_race_session.time.step);
            sr_set_fx_master(sr_master_step(sr_fx_master,0,amount));
        }
        snd_render(r->timed?r->ticks*.01f:r->dt);
    }
    if(r->pause_screen.active){
        sr_pause_held(&r->pause_screen,(uint32_t)r->race_ticks,sr_ui->volume);
        sr_pause_paint(&r->pause_screen,sr_ui->volume,(uint32_t)r->race_ticks);
    }
    sr_rumble_show(!r->demo && !r->paused && !r->pause_screen.active && !r->physics_error && !(sr_ui && sr_ui->order.replay));
    if(r->shot){write_ppm(r->shot);if(r->trace)fclose(r->trace);if(sr_world_log){fclose(sr_world_log);sr_world_log=NULL;}sr_host_close();glide_close();return 0;}
    if(r->window){show_picture();return SR_PICTURE;}
    g_show_to_k=0;g_show_fade=1;
    return SR_GO;
}

/* third piece, when the picture has been shown: the window's title; the attract race at its
   end blanks the screen once more */
static int sr_race_shown(sr_race *r)
{
    if(r->window)res_started();
    char title[200];snprintf(title,sizeof title,"OpenScreamer - Screamer Rally - CONTENT VIEWER - Track %d / Car %d - %s",r->track,r->car+1,os_gpu_backend_name(os_backend()));if(r->drive_mode)snprintf(title,sizeof title,"OpenScreamer - Screamer Rally - FREE DRIVE R2 - %.0f km/h - Gear %d - %s",r->drive.body.speed,r->drive.engine.gear,r->physics_error?"R TO RESET":r->paused?"PAUSED":os_gpu_backend_name(os_backend()));if(sr_session_on)snprintf(title,sizeof title,"OpenScreamer - Screamer Rally - RACE - Lap %d/%d - Pos %d/%d - %.0f km/h - %s",(sr_race_session.timing[0].laps<0?1:sr_race_session.timing[0].laps>=sr_race_session.rules.target_laps?sr_race_session.rules.target_laps:sr_race_session.timing[0].laps+1),sr_race_session.rules.target_laps,sr_race_session.place[0],sr_race_session.count,r->drive.body.speed,r->physics_error?"R TO RESET":r->paused?"PAUSED":(sr_race_session.timing[0].flags&1)?"FINISHED":os_gpu_backend_name(os_backend()));
    if(r->demo)snprintf(title,sizeof title,"OpenScreamer - Screamer Rally - Attract - %s",os_gpu_backend_name(os_backend()));
    if(r->window)host_title(title);
    if(r->demo_done && !os_highcolor() && sr_attract_blank(r->window,"after-emblem"))
        return SR_PICTURE;
    return SR_GO;
}

/* last piece: the attract race over, or a test's count of pictures reached; else round again */
static int sr_race_round(sr_race *r)
{
    if(r->demo_done){
        sr_ui->attract=0;
        sr_dos_store(sr_ui->profile.scores.data+0x68,(sr_ui_attract_index(sr_ui)+1)%3);sr_ui->unsaved=1;
        sr_ui->order.from_menu=0;
        sr_ui->name_needed=1;
        os_next(1,NULL,NULL);
        return SR_END;
    }
    if(++r->frames && (!getenv("OS_RALLY_BATTLE_CAPTURE") || r->battle) && getenv("OS_RALLY_FRAMES") && r->frames>=atoi(getenv("OS_RALLY_FRAMES"))){
        if(r->race_capture || r->battle_capture)write_ppm(r->race_capture?r->race_capture:r->battle_capture);
        if(r->battle_capture){
            int size[2],place[4];
            if(r->window && host_picture_place(size,place))
                printf("Rally Battle screen: frame=%dx%d window=%dx%d image=%d,%d,%d,%d\n",
                       FB_W,FB_H,size[0],size[1],place[0],place[1],place[2],place[3]);
            for(int i=0;i<2;i++){
                const sr_drive *d=sr_race_session.car+i;
                printf("Rally Battle view: player=%d car=%d automatic=%d entrants=%d position=%d,%d,%d frames=%u camera=%d\n",
                       i+1,sr_entrant_model[i],d->tuning.spec.automatic,sr_race_session.count,
                       d->body.position[0],d->body.position[1],d->body.position[2],d->frames,i?sr_second_camera.view:r->chase.view);
            }
            fflush(stdout);
        }
        r->running=0;
    }
    return r->running?SR_GO:SR_END;
}

static void sr_race_close(sr_race *r)
{
    if(r->trace)fclose(r->trace);if(sr_world_log){fclose(sr_world_log);sr_world_log=NULL;}sr_host_close();glide_close();
}

/* THE STEP (engine/flow.h): the pieces in their order, as far as the next picture */
static os_step_next sr_race_step(void *state,int *code)
{
    sr_race *r=state;
    for(;;){
        int next;
        switch(r->stage){
        case 0: next=sr_race_begin(r);r->stage=1;break;
        case 1: next=sr_race_ready(r);r->stage=sr_race_session.players?2:3;break;
        case 2: next=sr_race_link_ready(r);if(next!=SR_PICTURE)r->stage=3;break;       /* (waiting: the same again) */
        case 3: next=sr_race_time(r);r->stage=4;break;
        case 4: next=sr_race_meet(r);if(next!=SR_PICTURE)r->stage=5;break;
        case 5: next=sr_race_turn(r);r->stage=next==SR_FRAME?4:6;break;
        case 6: next=sr_race_overlay(r);r->stage=7;break;
        case 7: next=sr_race_shown(r);r->stage=8;break;
        default:next=sr_race_round(r);r->stage=3;
            if(next==SR_GO && !r->window)return OS_STEP_ON;         /* (a race without a screen: a turn and no picture) */
            break;
        }
        if(next==SR_GO || next==SR_FRAME)continue;
        if(next==SR_PICTURE)return OS_STEP_PICTURE;
        if(next==SR_END){sr_race_close(r);next=0;}
        *code=next;
        return OS_STEP_OVER;
    }
}

/* THE STATE (engine/state.h) of the race in hand: its record whole -- where it stands, the car
   driven and the camera, the clocks, the pause, the attract race.  What the record names
   outside itself is the beginning's to give: the tests' switches, the
   circuit's path and backdrop, the car's model, the mark the moving models go by. */
static sr_race *sr_race_now;               /* (the record is the flow's; this is for the list) */
void sr_race_state_list(os_state *io)
{
    static const size_t outside[]={
        offsetof(sr_race,demo_script),offsetof(sr_race,battle_capture),
        offsetof(sr_race,race_capture),offsetof(sr_race,race_keys),offsetof(sr_race,shot),
        offsetof(sr_race,backdrop)+offsetof(sky,pix),offsetof(sr_race,route),offsetof(sr_race,vehicle),
        offsetof(sr_race,sr_pose)+offsetof(car_pose,wheel_anchor),offsetof(sr_race,mesh_phase),
        offsetof(sr_race,trace)};
    if(sr_race_now)os_state_outside(io,sr_race_now,sizeof *sr_race_now,outside,sizeof outside/sizeof *outside);
    else os_state_pass(io,NULL,sizeof *sr_race_now);
}

/* a part of Rally: a race, or the viewer of its circuits.  It goes by steps. */
int sr_viewer(int argc,char **argv)
{
    sr_race *r=calloc(1,sizeof *r);
    if(!r)return 1;
    sr_race_now=r;
    os_flow_beginning(1);                   /* (the steps make it ready: sr_race_begin, a loading picture, sr_race_ready) */
    /* the arguments are read here: their place is the host's, not the race's to keep */
    r->argc=argc;
    r->arg_track=argc>2?atoi(argv[2]):0;
    r->shot=argc>4&&!strcmp(argv[3],"--shot")?argv[4]:NULL;
    r->at=argc>5?(float)atof(argv[5]):10.f;
    r->eye=argc>6?(float)atof(argv[6]):850;r->orbit=argc>7?(float)atof(argv[7]):0;
    os_flow_steps(sr_race_step,r);
    return 0;
}
