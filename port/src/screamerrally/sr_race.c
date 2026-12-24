#include <SDL.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/player_input.h"
#include "engine/render_format.h"
#include "host/port.h"
#include "host/sdl/controls.h"
#include "host/sdl/window.h"
#include "host/settings.h"
#include "common/art.h"
#include "common/backdrop.h"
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
#include "common/view.h"
#include "screamer/s1_draw.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_hud.h"
#include "screamer2/s2_race.h"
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

int rally_bkk_load(rally_bkk *asset,const char *file)
{
 FILE *f=fopen(file,"rb");
 if(!f)return 0;
 uint8_t header[24],palette[512];
 int ok=fread(header,1,sizeof header,f)==sizeof header && !memcmp(header,"VK56",4);
 unsigned w=ok?rally_ui_get32(header+8):0,h=ok?rally_ui_get32(header+12):0;
 ok=w && w<=640 && h && h<=400 && rally_ui_get32(header+16)==w*h &&
    fread(palette,1,sizeof palette,f)==sizeof palette;
 uint8_t *pixels=ok?malloc(w*h):NULL;
 ok=pixels && fread(pixels,1,w*h,f)==w*h;
 fclose(f);
 if(!ok){free(pixels);return 0;}
 asset->pixels=pixels;asset->width=w;asset->height=h;
 for(int i=0;i<256;i++)asset->palette[i]=os_read16(palette+i*2);
 return 1;
}

void rally_bkk_draw(const rally_bkk *asset)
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
  unsigned row=glide_resize?(unsigned)rally_glide_sprite_row(y,h,FB_H):y*h/FB_H;
  for(int x=0;x<FB_W;x++)fb[y*FB_W+x]=colours[asset->pixels[row*w+x*w/FB_W]];
 }
}

static int rally_read_backdrop(const char *file)
{
 rally_bkk asset={0};
 if(!rally_bkk_load(&asset,file))return 0;
 rally_bkk_draw(&asset);
 free(asset.pixels);
 return 1;
}

/* Upload the 2D game surface before the main track geometry is read. The
 * window keeps displaying it while the race resources replace the menu banks. */
static int rally_race_loading(int track,int category,SDL_Renderer *renderer,const char *capture)
{
 char path[96],records[2][32];
 rally_text_line texts[22];
 snprintf(path,sizeof path,"build/dec/GRAF2/LOAD_%d%c.BKK",track,g_s==2?'H':'L');
 int height=FB_H;
 /* STRT3FX stretches the picture over the 480 lines of the Voodoo buffer and
  * moves the four texts with it, but writes their letters at their own size. */
 const int glide=os_renderer() && FB_W==640;
 FB_H=glide?480:200*g_s;
 int ok=rally_read_backdrop(path);
 if(ok && (unsigned)category<3){
  g_fnt_file="build/dec/GRAF2/MENUL.FNT";
  g_spr_file="build/dec/GRAF2/MENUL.SPR";
  hud_load_format(1);
  int laps=rally_ui->profile.choice.laps;
  int length=rally_lap_slot(laps);
  ok=g_nfont>=3 && rally_load_local_text("build/dec/LOCAL/STRINGS.TXT",texts,22)==22
     && rally_loading_records(&rally_ui->profile.scores,category,track-1,length,records);
  if(ok){
   int offset=g_oy,clip[4];
   memcpy(clip,g_clip,sizeof clip);
   g_oy=0;g_clip[0]=g_clip[2]=0;g_clip[1]=FB_W;g_clip[3]=FB_H;
   const char *lines[]={texts[20],records[0],texts[21],records[1]};
   const int y[]={72,84,112,124};
   int native=g_hud_native,rally_text=g_rally_race_text;
   g_hud_native=1;g_rally_race_text=1;
   for(int i=0;i<4;i++){
    int font=(i&1)?1:2;
    int width=s2_text_wide(lines[i],font,2);
    int x=((320-width/g_s)>>1)*g_s;
    s2_text(x,glide?rally_glide_hud_y(y[i]*g_s):y[i]*g_s,lines[i],font,1,2);
   }
   g_hud_native=native;g_rally_race_text=rally_text;
   g_oy=offset;memcpy(g_clip,clip,sizeof clip);
  }
 }
 if(ok && capture)write_ppm(capture);
 if(ok && renderer){
  SDL_Texture *texture=sys_texture(FB_W,FB_H);
  if(texture){
   SDL_SetTextureColorMod(texture,255,255,255);
   show_picture(texture);SDL_RenderClear(renderer);SDL_RenderCopy(renderer,texture,NULL,NULL);SDL_RenderPresent(renderer);
  }else ok=0;
 }
 FB_H=height;
 return ok;
}
/* 0x12a77 publishes the camera angles as truncated turn-table indices.
 * Both endpoints have already passed through this step when interpolating
 * between fixed simulation updates for presentation. */
static float rally_camera_render_angle(float before,float now,float alpha)
{
 return s2_angle_between(rally_model_angle(before),rally_model_angle(now),alpha);
}
static camera rally_scene_camera(const rally_host_camera *chase,float alpha)
{
    camera out={0};
    const rally_chase_pose *before=&chase->previous,*now=&chase->current;
    out.x=s2_between(before->position[0],now->position[0],alpha);
    out.y=s2_between(before->position[2],now->position[2],alpha);
    out.z=s2_between(before->position[1],now->position[1],alpha);
    out.yaw=rally_camera_render_angle(before->yaw,now->yaw,alpha)-1.57079637f;
    out.pitch=s2_half_turn(rally_camera_render_angle(before->pitch,now->pitch,alpha));
    out.roll=-s2_half_turn(rally_camera_render_angle(before->roll,now->roll,alpha));
    return out;
}

/* STARTL 0x6d720 copies every second source column, from right to left
 * in the main picture. The camera extent at 0x139cf is also the row count. */
static void rally_render_mirror(const camera *rear,const sky *backdrop,int *art_ready)
{
    static os_pixel scratch[FB_MAXW*FB_MAXH];
    static int32_t trim[FB_MAXW*FB_MAXH];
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
    g_hide=g_car;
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
            int source=rally_glide_sprite_row(row,400,480);
            for(int x=0;x<FB_W;x++){
                int32_t pixel=trim[source*FB_W+x];
                if(pixel>=0)fb[row*FB_W+x]=(os_pixel)pixel;
            }
        }
    }else{LAY_TOP();pkc_draw(trim);}
}

/* STARTL 0x23b50 and STRT3FX 0x34af4. Each viewport has its own
 * depth pass. Preserve physical Voodoo pixel density for triangles. */
static void rally_battle_render_views(const camera views[2],const sky *backdrop,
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
/* Standalone Rally content viewer (roadmap R0/R1). This host deliberately does
 * not run Screamer 2's simulation, menus, records or audio. Shared content paths,
 * mesh/scene loaders and the opaque GPU service remain usable by other hosts. */
int rally_viewer(int argc,char **argv)
{
    rally_host_close();rally_session_on=0;rally_ui=os_slot(12);
    int ranked_playback=rally_ui && rally_ui->from_menu && rally_ui->replaying && rally_ui->dos_replay.count;
    float preview_phase=0;
    float *mesh_phase=rally_ui?&rally_ui->race_mesh_phase:&preview_phase;
    rally_mirror_on=0;
    rally_rear_camera=(rally_host_camera){.view=5};
    int mirror_held=0,mirror_art_ready=0,follow_held=0;
    rally_pause_screen pause_screen={0};
    const int demo=rally_ui && rally_ui->attract;
    const int battle=rally_ui && rally_ui->from_menu && rally_ui->battle_active;
    const int arcade=!demo && !battle && rally_ui && rally_ui->from_menu && rally_ui->race.mode==RALLY_ARCADE;
    const int championship=!demo && !battle && rally_ui && rally_ui->from_menu && rally_ui->race.mode==RALLY_CHAMPIONSHIP;
    const int solo_scores=arcade || championship || (!demo && !battle && rally_ui && rally_ui->from_menu && rally_ui->race.mode==RALLY_TIME_ATTACK);
    rally_solo_finish_time=0;rally_result_scroll=(rally_score_scroll_state){0};
    rally_battle_choice=0;rally_battle_blink_origin=SDL_GetTicks();
    int battle_result_input=0;
    const char *demo_script=demo && getenv("OS_RALLY_ATTRACT_TRACE")?getenv("OS_RALLY_MENU_SCRIPT"):NULL;
    const char *video_driver=getenv("SDL_VIDEODRIVER");
    const char *battle_capture=battle?getenv("OS_RALLY_BATTLE_CAPTURE"):NULL;
    const char *race_capture=!demo && rally_ui && rally_ui->from_menu?getenv("OS_RALLY_RACE_CAPTURE"):NULL;
    const int capture_headless=(battle_capture || race_capture) && video_driver && !strcmp(video_driver,"dummy");
    const char *race_keys=capture_headless?getenv("OS_RALLY_RACE_KEYS"):NULL;
    /* Legacy CSV traces still use a fixed-step accumulator. */
    const float capture_dt=capture_headless && getenv("OS_RALLY_CAPTURE_BATCH")?nextafterf(.08f,1.f):.04f;
    const int demo_headless=demo_script && video_driver && !strcmp(video_driver,"dummy");
    rally_attract attract={0};
    rally_text_line credits[160];
    int credit_count=0,skip_demo=0;
    memset(rally_dials,0,sizeof rally_dials);
    if(rally_ui && rally_ui->from_menu)rally_ui_env(&rally_ui->race);
    int track=argc>2?atoi(argv[2]):getenv("OS_TRACK")?atoi(getenv("OS_TRACK")):1;
    int car=getenv("OS_CAR")?atoi(getenv("OS_CAR")):0;
    if(track<1||track>7||car<0||car>4){fprintf(stderr,"Rally viewer: track 1..7 and OS_CAR=0..4 required\n");return 1;}
    int condition=getenv("OS_COND")?atoi(getenv("OS_COND")):0;
    if(condition<0 || condition>2){fprintf(stderr,"Rally: condition 0..2 required\n");return 1;}
    const char *shot=argc>4&&!strcmp(argv[3],"--shot")?argv[4]:NULL;
    float at=argc>5?(float)atof(argv[5]):10.f;
    int detail=getenv("OS_DETAIL")?atoi(getenv("OS_DETAIL")):rally_ui && rally_ui->from_menu?rally_ui->race.detail:2;
    fb=malloc(sizeof *fb*FB_MAXW*(FB_MAXH+TALL_ROWS));
    zb=malloc(sizeof *zb*FB_MAXW*(FB_MAXH+TALL_ROWS));
    idb=malloc(sizeof *idb*FB_MAXW*(FB_MAXH+TALL_ROWS));
    if(!fb||!zb||!idb)return 1;
    g_focal_x=112.f*g_s;g_focal_y=g_focal_x/g_yd*video_y_scale();
    SDL_Renderer *ren=NULL;SDL_Window *win=NULL;SDL_Texture *tex=NULL;
    if(!shot && !demo_headless && !capture_headless && !(rally_ui && rally_ui->from_menu && !demo && !battle && getenv("OS_RALLY_FAST_RACE"))){
        win=sys_window(&ren);
        if(!win || !ren)return 1;
    }
    const char *loading_capture=getenv("OS_RALLY_LOADING_CAPTURE");
    if(!demo && rally_ui && rally_ui->from_menu && !rally_ui->replaying
        && (ren || loading_capture)){
        int category=battle?4:championship?0:arcade?1:rally_ui->race.mode==RALLY_TIME_ATTACK?2:3;
        if(!rally_race_loading(track,category,ren,loading_capture)){
            fprintf(stderr,"Rally: failed to load track %d presentation\n",track);
            return 1;
        }
    }
    if(ren && !(tex=sys_texture(FB_W,FB_H)))return 1;
    if(!rally_load_visibility()){fprintf(stderr,"Rally: unreadable VIS.TAB\n");return 1;}
    os_rally_paths paths;
    if(!os_rally_content_paths(&paths,track,detail!=0,os_highcolor()?2:1,car+1,condition))return 1;
    char file[256];
    snprintf(file,sizeof file,"build/dec/MAP%d1/MAP%d.COL",track,track);pal_load(file);
    if(!os_highcolor()){
        /* The lookup tables use the six DAC bits. Expand them only when
         * presenting the indexed race framebuffer on an eight-bit display. */
        static uint32_t display_palette[256];
        for(int i=0;i<256;i++)
            display_palette[i]=g_pal[i]|((g_pal[i]>>6)&0x030303u);
        g_show_src=display_palette;
    }
    if(g_rally_memory_profile==RALLY_MEMORY_REDUCED && !os_renderer()){
        snprintf(file,sizeof file,"%s/MAP%d.WLB",paths.graphics,track);
        if(os_exists(file))snprintf(paths.materials,sizeof paths.materials,"%s/MAP%d.WLB",paths.graphics,track);
    }
    mlb_load(paths.materials);
    if(!g_nmat)return 1;
    if(os_renderer()){
        float quality=os_rally_track_texture_quality(g_rally_memory_profile,track);
        for(int i=0;i<g_nmat;i++)g_mat[i].texture_quality=quality;
    }
    static scene world;
    if(scene_load_rally(&world,paths.graphics,paths.geometry)<=0){fprintf(stderr,"Rally viewer: scene did not load\n");return 1;}
    g_scene=&world;g_detail=detail&3;
    g_far_z=g_detail==3?0.f:43808.f;g_drawdist=g_detail==3?DRAWDIST_FAR:DRAWDIST_ORIGINAL;
    int td[11];
    snprintf(file,sizeof file,"build/dec/MAP%d/MAP%dDAT.DTR",track,track);
    if(!s2_track_data(file,td)){fprintf(stderr,"Rally viewer: missing TRACK_DATA\n");return 1;}
    g_rally_track_far = detail==2 ? -td[0] : -(int)(td[0]*.8);
    if(g_detail!=3)g_far_z=(float)g_rally_track_far;
    g_ground_colour=os_highcolor()?(int)os_pixel565(os_pack565(0xff000000u|(unsigned)(td[1]&255)<<16|(unsigned)(td[2]&255)<<8|(unsigned)(td[3]&255))):td[4]&255;
    s2_blend_make(td+5,td+8);g_have_smg=1;s2_dark_make();
    g_s2_cond=condition;g_fade_on=0;
    if(condition) {
        snprintf(file,sizeof file,"%s/DEPTH%d.DPT",paths.graphics,condition==2?2:1);
        FILE*f=os_fopen(file,"rb");size_t wanted=os_highcolor()?sizeof g_dpt:65536;
        g_fade_on=f && fread(g_dpt,1,wanted,f)==wanted;if(f)fclose(f);if(!g_fade_on){fprintf(stderr,"Rally: missing condition depth table\n");return 1;}
        g_fade_near=condition==2?0:6000;g_fade_far=condition==2?25000:35000;
        g_ground_colour=condition==1?0:os_highcolor()?(int)os_pixel565(0xbdf7):0x13;
    }
    /* STRT3FX 0x38163 packs TRACK_DATA's RGB into the word at 0x81e1c for a
     * day circuit and 0x3819d clears it for the night; fog (0x381ab) leaves
     * it alone. No other instruction writes it, and 0x7b2d1 reads it for the
     * backdrop of the menu rooms too. */
    if(rally_ui && condition!=2){
        rally_ui->glide_clear=condition?0:os_pack565(0xff000000u|(unsigned)(td[1]&255)<<16|(unsigned)(td[2]&255)<<8|(unsigned)(td[3]&255));
        rally_ui->glide_clear_set=1;
    }
    static path route;
    snprintf(file,sizeof file,"build/dec/MAP%d/MAP%dOPP.SPL",track,track);
    if(path_build(&route,file)){fprintf(stderr,"Rally viewer: camera path did not load\n");return 1;}
    path_drape(&route);
    sky backdrop={0};
    /* Some supplied maps have no sky; that is represented by the content. */
    if(condition!=2 && os_exists(paths.sky) && sky_load(&backdrop,paths.sky)){fprintf(stderr,"Rally viewer: damaged backdrop\n");return 1;}
    static mesh vehicle;
    if(!getenv("OS_NOCARS")) {
        snprintf(file,sizeof file,"%s.MLB",paths.car);int base=mlb_add(file);
        snprintf(file,sizeof file,"%s.3DX",paths.car);
        if(base<0||mesh_load_rally_vehicle(&vehicle,file)){fprintf(stderr,"Rally viewer: car did not load\n");return 1;}
        mesh_rebase(&vehicle,base);
        g_ncar=1;g_car[0]=(scene_object){.m=&vehicle,.radius=mesh_reach(&vehicle),.phase=-1};
        g_env_mat=mlb_add(paths.environment);
        if(g_env_mat<0){fprintf(stderr,"Rally viewer: reflection library did not load\n");return 1;}
    }
    int drive_mode=(!shot && !getenv("OS_RALLY_VIEWER")) || getenv("OS_RALLY_RUN")!=NULL;
    const int original_projection = !drive_mode ? RALLY_PROJECT_OFF :
        os_renderer() ? RALLY_PROJECT_GLIDE : RALLY_PROJECT_SOFTWARE;
    g_rally_projection_rows=FB_H;g_rally_projection_centre=os_renderer()?260:130*g_s;
    if (original_projection) {
        g_focal_x = 256.f * FB_W / 640.f;
        g_focal_y = 256.f * FB_H / 400.f;
    }
    printf("Rally %s: track=%d car=%d geometry=%s colours=%s renderer=%s backend=%s\n",
           drive_mode?"driving":"viewer",track,car+1,paths.geometry,os_highcolor()?"65K":"256",os_renderer()?"3Dfx":"software",os_gpu_backend_name(os_backend()));fflush(stdout);
    rally_drive drive={0},start_drive={0};car_pose rally_pose={0};
    rally_reflection_motion slide[RALLY_ENTRANTS+1]={0};
    FILE *trace=NULL;
    rally_host_camera chase={.far_view=1,.view=3,.reflection_rate=.008f};
    if(getenv("OS_RALLY_VIEW")){
        int view=atoi(getenv("OS_RALLY_VIEW"));
        if(view!=2 && view!=4 && view!=6 && view!=3){fprintf(stderr,"Rally: unsupported camera view %d\n",view);return 1;}
        chase.view=view;chase.far_view=view==3;
    }
    if(drive_mode) {
        if(!rally_load_world(&paths)){fprintf(stderr,"Rally: invalid track collision data\n");return 1;}
        camera start;path_at(&route,at,0,&start);
        if(!g_ncar || !rally_prepare_drive(&drive,&paths,track,car,&start)){fprintf(stderr,"Rally: failed to initialize vehicle or terrain parameters\n");return 1;}
        start_drive=drive;
        if((getenv("OS_RALLY_RACE") || (!shot && !getenv("OS_RALLY_FREE"))) && !rally_host_session(&drive,track,car,&paths)){
            fprintf(stderr,"Rally race: initialization failed\n");
            if(rally_ui && rally_ui->from_menu && rally_ui->race.mode==RALLY_TIME_ATTACK && rally_ui->dos_ghost.count){
                rally_ui->return_to_garage=1;
                rally_ui->from_menu=0;
                rally_host_close();glide_close();os_next(1,NULL,NULL);return 0;
            }
            return 1;
        }
        if(rally_session_on) {
            for(int i=1;i<rally_race_session.count;i++) {
                static mesh opponent[RALLY_ENTRANTS];char name[128];
                snprintf(name,sizeof name,"%s/AUTO%d.MLB",paths.cars,rally_entrant_model[i]+1);int base=mlb_add(name);if(base<0)return 1;
                snprintf(name,sizeof name,"%s/AUTO%d.3DX",paths.cars,rally_entrant_model[i]+1);if(mesh_load_rally_vehicle(opponent+i,name))return 1;mesh_rebase(opponent+i,base);
                g_car[i]=g_car[0];g_car[i].m=opponent+i;g_car[i].radius=mesh_reach(opponent+i);
            }
            g_ncar=rally_race_session.count;
            if(rally_attack.active){
                static mesh ghost;int model=rally_attack.info.choice.car+1;
                snprintf(file,sizeof file,"%s/AUTO%d.MLB",paths.cars,model);int base=mlb_add(file);if(base<0)return 1;
                snprintf(file,sizeof file,"%s/AUTO%d.3DX",paths.cars,model);if(mesh_load_rally_vehicle(&ghost,file))return 1;
                mesh_rebase(&ghost,base);
                rally_attack.vehicle=&g_car[g_ncar++];
                *rally_attack.vehicle=g_car[0];
                rally_attack.vehicle->m=&ghost;
                rally_attack.vehicle->radius=mesh_reach(&ghost);
            }
            if(!rally_effects_init(&paths))return 1;
            rally_audio_start(track);
            if(rally_ui){
                rally_ui->cd_repeat_track=0;
                rally_ui->menu_cd_track=demo?3:6;
            }
            if(demo){if(rally_ui->race.music && !rally_ui->cd_tray_open)rally_cd_request(2,1);}
            else rally_ui_music_start(track);
            rally_load_local_text("build/dec/LOCAL/GAME.TXT",rally_game_text,64);
            if(rally_ui && rally_ui->from_menu){
                rally_cd_volume(rally_ui->volume[0]);
            }
            if(!demo && !rally_ui_replay_begin(&paths,track,&rally_race_session)){rally_host_close();if(rally_ui && rally_ui->from_menu){rally_ui->from_menu=0;rally_ui->replaying=0;os_next(1,NULL,NULL);return 0;}return 1;}
            g_fnt_file="build/dec/GAME1/GAMEL.FNT";g_spr_file=demo?"build/dec/GAME1/ATTRACTL.SPR":"build/dec/GAME1/GAMEL.SPR";hud_load();if(!g_nfont)return 1;
            if(demo){
                credit_count=rally_load_local_text("build/dec/LOCAL/ATTRACT.TXT",credits,160);
                if(g_nspr!=4 || credit_count<3 || credits[credit_count-1][0]!='#')return 1;
                controls_init(NULL);controls_rally_menu_bindings(1);controls_menu_mode(1);controls_start_back(SDLK_RETURN,SDLK_ESCAPE);
            }
        }
        if(rally_session_on && !rally_host_load_cameras(&chase,track))return 1;
        if(rally_session_on && rally_ui && rally_ui->from_menu && !getenv("OS_RALLY_VIEW")){
            unsigned mode=rally_race_session.mode | (rally_ui->replaying?0x100u:0);
            int saved=ranked_playback?rally_dos_word(rally_ui->dos_replay.header+344+0x178):
                                              rally_dos_word(rally_ui->profile.scores.data+0x78);
            chase.view=rally_camera_initial_view(mode,saved);
            chase.far_view=chase.view==3;
            if(!demo && !rally_ui->replaying)rally_dos_store(rally_ui->profile.scores.data+0x78,chase.view);
            if(condition==1 && chase.view==1){g_fade_near=0;g_fade_far=27000;}
        }
        rally_easing_coefficients(rally_easing_row(.04f),chase.easing);
        rally_host_camera_update(&chase,&drive,1,rally_race_session.time.step);
        if(battle){
            rally_second_camera=(rally_host_camera){.far_view=chase.far_view,.view=chase.view};
            rally_second_camera.trackside=chase.trackside;
            rally_second_camera.trackside.followed=1;
            memcpy(rally_second_camera.easing,chase.easing,sizeof chase.easing);
            rally_host_camera_update(&rally_second_camera,&rally_race_session.car[1],1,rally_race_session.time.step);
        }
        if(getenv("OS_RALLY_SNAPSHOT")) {
            FILE *snapshot=fopen(getenv("OS_RALLY_SNAPSHOT"),"wb");if(!snapshot)return 1;
            uint32_t size=(uint32_t)sizeof drive;
            int ok=fwrite("RALLYR2",1,8,snapshot)==8 && fwrite(&size,4,1,snapshot)==1 && fwrite(&drive,sizeof drive,1,snapshot)==1;
            if(fclose(snapshot) || !ok)return 1;
        }
        if(getenv("OS_RALLY_WORLDLOG")){rally_world_log=fopen(getenv("OS_RALLY_WORLDLOG"),"w");if(!rally_world_log)return 1;}

        memcpy(rally_pose.role,drive.model.role,sizeof rally_pose.role);rally_pose.per_wheel=1;g_car[0].pose=&rally_pose;
        printf("Rally simulation: native player physics\n");
        if(getenv("OS_RALLY_TRACE")){trace=fopen(getenv("OS_RALLY_TRACE"),"w");if(!trace)return 1;fprintf(trace,"frame,x,height,z,heading,speed,rpm,gear,grounded,collisions\n");}
        if(getenv("OS_RALLY_RUN")) {
            int steps=atoi(getenv("OS_RALLY_RUN"));if(steps<0 || steps>100000)return 1;
            for(int i=0;i<steps;i++) {
                if(!rally_host_tick(&drive,&chase,1,trace,0,0,(i+1u)*4)){if(trace)fclose(trace);return 1;}
                if(rally_session_on)*mesh_phase=rally_mesh_phase(*mesh_phase,rally_race_session.time.step);
                if(rally_session_on && getenv("OS_RALLY_UNTIL_FINISH")){int all=1;for(int c=0;c<rally_race_session.count;c++)if(!(rally_race_session.timing[c].flags&1))all=0;if(all)break;}
            }
            if(!rally_host_report())return 1;
            if(rally_session_on)printf("Rally race: frames=%u lap=%d progress=%.5f finished=%u time=%.4f place=%d collisions=%u\n",rally_race_session.frames,rally_race_session.timing[0].laps,rally_race_session.cursor[0].progress,rally_race_session.timing[0].flags,rally_race_session.timing[0].race_time,rally_race_session.place[0],rally_race_session.collisions);
            if(rally_session_on)for(int i=0;i<rally_race_session.count;i++)printf("Rally entrant %d: lap=%d finished=%u frames=%u speed=%.3f\n",i,rally_race_session.timing[i].laps,rally_race_session.timing[i].flags,rally_race_session.car[i].frames,rally_race_session.car[i].body.speed);
            printf("Rally drive: frames=%u position=%d,%d,%d speed=%.3f gear=%d collisions=%d\n",drive.frames,drive.body.position[0],drive.body.position[1],drive.body.position[2],drive.body.speed,drive.engine.gear,drive.collisions);
        }
    }
    if(!demo && rally_ui && rally_ui->from_menu && getenv("OS_RALLY_FAST_RACE")){
        for(unsigned n=0;n<100000;n++){
            if(rally_ui->replaying && rally_race_session.frames>=rally_public_frames)break;
            if(!rally_host_tick(&drive,&chase,1,trace,4,0,(n+1)*4))return 1;
            *mesh_phase=rally_mesh_phase(*mesh_phase,rally_race_session.time.step);
            if(rally_ui->replaying && rally_race_session.frames>=rally_public_frames)break;
            if(battle && (rally_race_session.timing[0].flags&rally_race_session.timing[1].flags&1))break;
            int all=1;for(int i=0;i<rally_race_session.count;i++)if(!(rally_race_session.timing[i].flags&1))all=0;
            if(!battle && !rally_ui->replaying && (race_capture || solo_scores) && (rally_race_session.timing[0].flags&1))break;
            if(!battle && !rally_ui->replaying && all){rally_host_close();glide_close();os_next(1,NULL,NULL);return 0;}
        }if((!rally_ui->replaying && !(rally_race_session.timing[0].flags&1)) || (battle && !(rally_race_session.timing[1].flags&1)))return 1;
    }
    int running=1,paused=!drive_mode,frames=0,physics_error=0;double accumulator=0;
    float orbit=argc>7?(float)atof(argv[7]):0,eye=argc>6?(float)atof(argv[6]):850;
    /* The original race polls its 100 Hz counter once per game frame.
     * Old CSV input traces and non-session terrain previews use 40 ms. */
    int timed=rally_session_on && !shot && !getenv("OS_RALLY_REPLAY") && !getenv("OS_RALLY_RECORD");
    Uint64 last=SDL_GetPerformanceCounter(),race_ticks=win?SDL_GetTicks64()/10:0;
    float replay_target=rally_race_session.clock;
    uint32_t effect_origin=0;
    float replay_step=0;
    float attract_step=0;
    do {
        unsigned ticks=0;
        int resumed=0;
        rally_clock_sample draw_time={0};
        Uint64 previous_race_ticks=race_ticks;
        if(timed){
            Uint64 now=race_ticks+4;
            if(capture_headless && getenv("OS_RALLY_CAPTURE_BATCH"))now+=4;
            else if(!demo_script && !capture_headless && win){
                while((now=SDL_GetTicks64()/10)==race_ticks)SDL_Delay(1);
            }
            Uint64 delta=now-race_ticks;
            ticks=delta>UINT32_MAX?UINT32_MAX:(unsigned)delta;
            race_ticks=now;
        }
        else race_ticks=win?SDL_GetTicks64()/10:race_ticks+4;
        if(rally_session_on && rally_ui){
            int synthetic=!win || demo_script || capture_headless;
            uint32_t delta=(uint32_t)(race_ticks-previous_race_ticks);
            rally_cd_poll(synthetic?rally_ui->cd_clock+delta:(uint32_t)race_ticks);
        }
        if(demo)attract_step=rally_race_clock(attract_step,timed?ticks:4).step;
        Uint64 now=SDL_GetPerformanceCounter();float dt=(float)((double)(now-last)/SDL_GetPerformanceFrequency());last=now;
        if(dt>.1f)dt=.1f;
        if(capture_headless || (!win && getenv("OS_RALLY_FAST_RACE")))dt=capture_dt;
        if(demo_script){
            char ch=demo_script[rally_ui->script_at];
            if(!ch)break;
            rally_ui->script_at++;
            skip_demo=ch=='E' || ch=='X';
            dt=.04f;
        }
        if(!shot) {
            if(battle && !battle_result_input && (rally_race_session.timing[0].flags&rally_race_session.timing[1].flags&1)){
                battle_result_input=1;controls_rally_menu_bindings(1);controls_menu_mode(1);controls_start_back(SDLK_RETURN,SDLK_ESCAPE);
                if(getenv("OS_RALLY_NAME_TRACE"))
                    printf("Rally Battle finish: entrants=%d places=%d,%d seconds=%.2f,%.2f frames=%u views=%d,%d targets=%d,%d\n",
                           rally_race_session.count,rally_race_session.place[0],rally_race_session.place[1],
                           rally_race_session.timing[0].race_time,rally_race_session.timing[1].race_time,
                           rally_race_session.frames,chase.view,rally_second_camera.view,
                           chase.trackside.followed,rally_second_camera.trackside.followed);
            }
            int solo_result=solo_scores && rally_ui->reported && !rally_ui->replaying && rally_solo_finish_time>=4.f;
            if(solo_result && !rally_ui->score_ready){
                rally_ui_race_score(&rally_race_session);
                if(getenv("OS_RALLY_NAME_TRACE"))
                    printf("Rally result table: frame=%u mode=%d\n",rally_race_session.frames,rally_ui->race.mode);
            }
            if(solo_result && !battle_result_input){
                battle_result_input=1;controls_rally_menu_bindings(1);controls_menu_mode(1);controls_start_back(SDLK_RETURN,SDLK_ESCAPE);
            }
            const char *script=getenv("OS_RALLY_MENU_SCRIPT");
            int queued=script && script[rally_ui->script_at];
            if(battle_result_input && queued){
                char ch=script[rally_ui->script_at++];
                SDL_Keycode key=ch=='L'?SDLK_LEFT:ch=='R'?SDLK_RIGHT:ch=='E'?SDLK_RETURN:0;
                if(ch=='Q'){running=0;break;}
                if(key){
                    SDL_Event injected={.type=SDL_KEYDOWN};
                    injected.key.keysym.sym=key;SDL_PushEvent(&injected);
                }
            }
            if(race_keys){
                char ch=*race_keys++;
                if(!ch)race_keys=NULL;
                SDL_Keycode key=ch=='X'?SDLK_ESCAPE:ch=='U'?SDLK_UP:ch=='D'?SDLK_DOWN:
                                ch=='L'?SDLK_LEFT:ch=='R'?SDLK_RIGHT:
                                ch=='E'?SDLK_RETURN:ch=='T'?SDLK_F11:
                                (ch>='1' && ch<='9')?SDLK_F1+ch-'1':0;
                if(key){
                    SDL_Event injected={.type=SDL_KEYDOWN};
                    injected.key.keysym.sym=key;SDL_PushEvent(&injected);
                }
            }
            unsigned camera_keys=0;
            int cycle_camera=0,mirror_press=0,follow_press=0;
            SDL_Event ev;
            int sample_navigation=(demo && !demo_script) || (battle_result_input && !queued);
            for(;;) {
                int key;
                if(controls_poll(&ev)){
                    if(ev.type==SDL_QUIT)running=0;
                    if(ev.type!=SDL_KEYDOWN || (ev.key.repeat && !(pause_screen.active && pause_screen.player)))continue;
                    key=ev.key.keysym.sym;
                    if(sample_navigation && key!=SDLK_F12)key=controls_rally_menu_key(&g_player[0],key,demo);
                }else{
                    if(!sample_navigation)break;
                    sample_navigation=0;
                    key=controls_rally_menu_key(&g_player[0],0,demo);
                    if(!key)break;
                    ev=(SDL_Event){0};
                }
                if(battle_result_input && key!=SDLK_F11 && key!=SDLK_F12){
                    unsigned event=key==SDLK_LEFT?4:key==SDLK_RIGHT?8:
                                   (key==SDLK_RETURN || key==SDLK_KP_ENTER)?16:0;
                    int before=rally_battle_choice;
                    int has_replay=solo_result && arcade && rally_ui->score_replay;
                    int flags=0,play_replay=0;
                    if(championship && solo_result){
                        if(event==4)rally_battle_choice=0;
                        if(event==8 && rally_ui->score_replay)rally_battle_choice=1;
                        if(event==16){
                            play_replay=rally_ui->score_replay && !rally_battle_choice;
                            flags=play_replay?1:3;
                        }
                    }else if(has_replay){
                        if(event==4 && rally_battle_choice>0)rally_battle_choice--;
                        if(event==8 && rally_battle_choice<2)rally_battle_choice++;
                        if(event==16){
                            flags=rally_battle_choice==2?3:1;
                            play_replay=rally_battle_choice==0;
                        }
                    }else flags=rally_battle_result_event(&rally_battle_choice,event);
                    if(rally_battle_choice!=before){
                        rally_battle_blink_origin=SDL_GetTicks()-320;
                        controls_rally_consume(key);
                    }
                    if(flags){
                        if(solo_result)rally_ui_save_attack(&rally_race_session);
                        if(getenv("OS_RALLY_NAME_TRACE"))printf("Rally %s result: exit_flags=%d\n",arcade?"Arcade":championship?"Championship":solo_result?"Time Attack":"Battle",flags);
                        if(championship && !rally_ui->champ_saved){
                            rally_champ_standings live=rally_champ_live_table(&rally_race_session);
                            rally_ui->champ_table.count=live.count;
                            for(int i=0;i<live.count;i++){
                                int rank=live.drivers[i].rank;
                                rally_ui->places[i]=rank;
                                rally_ui->times[i]=live.drivers[i].time;
                                rally_ui->champ_table.drivers[rank-1]=live.drivers[i];
                            }
                            rally_ui->champ_saved=1;
                        }
                        if(play_replay){
                            rally_ui->replay_from_score=1;
                            rally_ui_launch(rally_ui->race,1);
                        }else if(championship){
                            rally_ui->champ_status=rally_championship_result(&rally_ui->profile,rally_ui->places);
                            if(!rally_ui_save())snprintf(rally_ui->message,sizeof rally_ui->message,"PROGRESSI NON SALVATI: CONTROLLARE IL PROFILO");
                            if(getenv("OS_RALLY_NAME_TRACE"))printf("Rally league: championship=%d round=%d\n",
                                rally_ui->champ_status,rally_ui->profile.championship.round);
                            rally_ui->result=1;rally_ui->from_menu=0;os_next(1,NULL,NULL);
                        }else if(flags==1)rally_ui_launch(rally_ui->race,0);
                        else{
                            rally_ui->return_to_multiplayer=battle;
                            rally_ui->return_to_garage=solo_result && !arcade;
                            rally_ui->return_to_circuit=arcade;
                            rally_ui->result=0;rally_ui->from_menu=0;
                            os_next(1,NULL,NULL);
                        }
                        running=0;break;
                    }
                    continue;
                }
                if(demo && key!=SDLK_F11 && key!=SDLK_F12){
                    if(key==SDLK_RETURN || key==SDLK_KP_ENTER || key==SDLK_ESCAPE)skip_demo=1;
                    continue;
                }
                if(pause_screen.active && key!=SDLK_F11 && key!=SDLK_F12){
                    int was_player=pause_screen.player;
                    int action=rally_pause_input(&pause_screen,key,(Uint32)race_ticks,rally_ui->volume);
                    if(!was_player && pause_screen.player)effect_origin=(uint32_t)race_ticks;
                    if(!pause_screen.active){
                        if(pause_screen.player){
                            rally_dos_store(rally_ui->profile.scores.data+0x6c,rally_ui->volume[0]);
                            rally_dos_store(rally_ui->profile.scores.data+0x74,rally_ui->volume[1]);
                        }
                        controls_menu_mode(0);controls_start_back(SDLK_SPACE,SDLK_ESCAPE);
                        int target=rally_ui->volume[1];
                        rally_set_fx_master(rally_master_step(rally_fx_master,target,target));
                        paused=0;resumed=1;
                    }
                    if(action==RALLY_RESTART || action==RALLY_LEAVE){
                        if(action==RALLY_RESTART)rally_ui_launch(rally_ui->race,0);
                        else{
                            if(championship)rally_ui_leave_championship(&rally_race_session);
                            rally_ui->return_to_multiplayer=battle;
                            rally_ui->return_to_circuit=!battle && rally_ui->race.mode==RALLY_ARCADE;
                            rally_ui->from_menu=0;rally_ui->replaying=0;os_next(1,NULL,NULL);
                        }
                        running=0;break;
                    }
                    continue;
                }
                if((key==SDLK_ESCAPE || key==SDLK_SPACE) && rally_session_on &&
                   rally_ui && rally_ui->from_menu && !rally_ui->replaying && !physics_error &&
                   !(rally_race_session.timing[0].flags&1)){
                    rally_pause_begin(&pause_screen,rally_ui->race.mode==RALLY_CHAMPIONSHIP,(Uint32)race_ticks);
                    controls_menu_mode(1);controls_start_back(SDLK_PAUSE,SDLK_ESCAPE);
                    paused=1;continue;
                }
                if(key==SDLK_ESCAPE){running=0;if(rally_ui && rally_ui->from_menu){rally_ui->from_menu=0;rally_ui->replaying=0;os_next(1,NULL,NULL);}}
                if(key==SDLK_SPACE){paused=!paused;if(rally_ui && rally_ui->from_menu)snd_cd_pause(paused);if(rally_session_on)rally_audio_pause(paused);}
                if(key==SDLK_r && drive_mode && rally_ui && rally_ui->from_menu && !rally_ui->replaying){rally_ui_launch(rally_ui->race,0);rally_host_close();glide_close();return 0;}
                if(key==SDLK_r && drive_mode && !(rally_ui && rally_ui->from_menu)){drive=start_drive;memset(slide,0,sizeof slide);if(rally_session_on){rally_host_close();if(!rally_host_session(&drive,track,car,&paths))return 1;for(int i=0;i<RALLY_ENTRANTS;i++)snd_stop(rally_engine_voice[i]);snd_close();rally_audio_start(track);}rally_host_camera_update(&chase,&drive,1,rally_race_session.time.step);physics_error=0;paused=0;accumulator=0;}
                if(key==SDLK_a)orbit-=.25f;if(key==SDLK_d)orbit+=.25f;
                if(key==SDLK_w)eye+=150;if(key==SDLK_s)eye-=150;
                if(eye<150)eye=150;
                if(key>=SDLK_F1 && key<=SDLK_F10)camera_keys|=1u<<(key-SDLK_F1);
                if(key==SDLK_c)cycle_camera=1;
                if(key==SDLK_m)mirror_press=1;
                if(key==SDLK_F11){
                    if(rally_ui && rally_ui->replaying && !(ev.key.keysym.mod&KMOD_GUI))follow_press=1;
                    else if(win)SDL_SetWindowFullscreen(win,SDL_GetWindowFlags(win)&SDL_WINDOW_FULLSCREEN_DESKTOP?0:SDL_WINDOW_FULLSCREEN_DESKTOP);
                }
                if(key==SDLK_F12){char name[64];snprintf(name,sizeof name,"rally_viewer_%03d.ppm",frames);write_ppm(name);}
                if(!(rally_ui && rally_ui->from_menu) && (key==SDLK_PAGEUP||key==SDLK_PAGEDOWN||(key==SDLK_c && !drive_mode) || (rally_session_on && (key==SDLK_n || key==SDLK_l)))) {
                    if(key==SDLK_n){char value[8];snprintf(value,sizeof value,"%d",(condition+1)%3);setenv("OS_COND",value,1);}
                    if(key==SDLK_l){int laps=rally_race_session.rules.target_laps;setenv("OS_RALLY_LAPS",laps==1?"3":laps==3?"5":"1",1);}
                    int next=key==SDLK_PAGEUP?(track+5)%7+1:key==SDLK_PAGEDOWN?track%7+1:track;
                    char dir[32],num[8],model[8];snprintf(dir,sizeof dir,"build/dec/MAP%d",next);snprintf(num,sizeof num,"%d",next);
                    snprintf(model,sizeof model,"%d",key==SDLK_c?(car+1)%5:car);setenv("OS_CAR",model,1);
                    res_started();rally_host_close();glide_close();os_next(3,dir,num);return 0;
                }
            }
            if(!running)break;
            const Uint8 *keys=SDL_GetKeyboardState(NULL);
            if(drive_mode && !paused && !demo && !pause_screen.active && !battle_result_input){
                if(!(rally_race_session.mode&0x180) && !(rally_ui && rally_ui->replaying)){
                    int down=keys[SDL_SCANCODE_M] || mirror_press;
                    if(down && !mirror_held){
                        rally_mirror_on^=1;
                        if(rally_mirror_on)rally_host_camera_update(&rally_rear_camera,&drive,1,rally_race_session.time.step);
                    }
                    mirror_held=down;
                }
                for(int i=0;i<10;i++)
                    if(keys[SDL_SCANCODE_F1+i])camera_keys|=1u<<i;
                unsigned camera_mode=rally_race_session.mode;
                if(rally_ui && rally_ui->replaying)camera_mode|=0x100;
                /* STARTL 0x255bd: F11 reattaches the replay camera to the
                 * next entrant and invalidates its roadside row. */
                int follow_down=keys[SDL_SCANCODE_F11] && !(SDL_GetModState()&KMOD_GUI);
                if((follow_press || (follow_down && !follow_held)) && rally_session_on){
                    int next=rally_camera_replay_target(camera_mode,rally_race_session.timing[0].flags,
                                                        chase.trackside.followed,rally_race_session.count);
                    if(next>=0){chase.trackside.followed=next;chase.trackside.index=-1;}
                }
                follow_held=follow_down;
                for(int player=0;player<(battle?2:1);player++){
                    rally_host_camera *camera_state=player?&rally_second_camera:&chase;
                    unsigned flags=rally_session_on?rally_race_session.timing[player].flags:0;
                    int view=rally_camera_key_view(camera_keys,player,camera_mode,flags);
                    if(cycle_camera && !player && !camera_keys && !(flags&2)){
                        const int views[]={2,4,6,3};
                        int i=0;
                        while(i<3 && views[i]!=camera_state->view)i++;
                        view=views[(i+1)%4];
                    }
                    if(!view || view==camera_state->view)continue;
                    camera_state->view=view;
                    camera_state->far_view=view==3;
                    if(!player && rally_ui && rally_ui->from_menu && !rally_ui->replaying && view!=1)
                        rally_dos_store(rally_ui->profile.scores.data+0x78,view);
                    camera_state->trackside.index=-1;
                    if(condition==1){g_fade_near=view==1?0:6000;g_fade_far=view==1?27000:35000;}
                    if(timed)camera_state->snap_pending=1;
                    else rally_host_camera_update(camera_state,player?&rally_race_session.car[player]:&drive,1,rally_race_session.time.step);
                }
            }
            if(!drive_mode) {
                at+=(keys[SDL_SCANCODE_RIGHT]-keys[SDL_SCANCODE_LEFT])*40.f*dt;
                if(!paused)at+=30.f*dt;
            } else if(!paused && !resumed) {
                int replay=rally_ui && rally_ui->replaying;
                if(timed && replay){
                    /* STARTL 0x24052 compares the two published float
                     * clocks before fetching, even if the next sample overshoots. */
                    rally_clock_sample presentation=rally_race_clock(replay_step,ticks);
                    replay_step=presentation.step;
                    replay_target+=presentation.elapsed;
                    draw_time=presentation;
                    *mesh_phase=rally_mesh_phase(*mesh_phase,presentation.step);
                    while(rally_race_session.clock<replay_target && rally_race_session.frames<rally_public_frames){
                        if(!rally_host_tick(&drive,&chase,0,trace,0,timed,(uint32_t)race_ticks-effect_origin)){physics_error=1;paused=1;break;}
                    }
                    float fraction=rally_replay_fraction(replay_target,rally_race_session.clock,rally_race_session.time.elapsed);
                    for(int i=0;i<rally_race_session.count;i++)rally_drive_publish_pose(rally_race_session.car+i,fraction);
                    drive=rally_race_session.car[0];
                }else if(timed){
                    /* A capture may batch two original game frames per draw. */
                    int batch=capture_headless && getenv("OS_RALLY_CAPTURE_BATCH")?2:1;
                    for(int i=0;i<batch;i++){
                        if(!rally_host_tick(&drive,&chase,0,trace,ticks/batch,timed,(uint32_t)(race_ticks-(batch-1-i)*(ticks/batch))-effect_origin)){physics_error=1;paused=1;break;}
                        *mesh_phase=rally_mesh_phase(*mesh_phase,rally_race_session.time.step);
                        draw_time.elapsed+=rally_race_session.time.elapsed;
                        draw_time.step+=rally_race_session.time.step;
                    }
                }else{
                    accumulator+=dt;
                    while(accumulator>=.04){
                        if(replay && rally_race_session.frames==rally_public_frames){accumulator=0;break;}
                        if(!rally_host_tick(&drive,&chase,0,trace,0,timed,(uint32_t)race_ticks-effect_origin)){physics_error=1;paused=1;accumulator=0;break;}
                        if(rally_session_on)*mesh_phase=rally_mesh_phase(*mesh_phase,.04f);
                        accumulator-=.04;
                    }
                }
            }
        }
        if(!demo && !battle && rally_ui && rally_ui->from_menu && rally_session_on){
            int all=1;for(int i=0;i<rally_race_session.count;i++)if(!(rally_race_session.timing[i].flags&1))all=0;
            if(rally_ui->replaying && rally_race_session.frames==rally_public_frames){
                int restore_board=rally_ui->replay_from_score;
                rally_ui_finish(&rally_race_session);
                if(restore_board){
                    rally_ui->replay_from_score=0;rally_ui->from_menu=1;
                    rally_solo_finish_time=4.f;
                }else{
                    if(trace)fclose(trace);
                    rally_host_close();glide_close();os_next(1,NULL,NULL);return 0;
                }
            }else if(!rally_ui->replaying && !solo_scores && all && rally_solo_finish_time>=4.f){
                if(trace)fclose(trace);
                rally_host_close();glide_close();os_next(1,NULL,NULL);return 0;
            }
        }
        /* STARTL 0x23c96 consumes the replay records before 0x23d24
         * dispatches the camera once for each viewport actually drawn.
         * The first draw after F4 uses the snapped, still signed angles. */
        if(timed && !paused && !resumed && !pause_screen.active){
            for(int player=0;player<1+battle;player++){
                rally_host_camera *view=player?&rally_second_camera:&chase;
                rally_host_camera_update(view,player?&rally_race_session.car[player]:&drive,view->snap_pending,draw_time.step);
                view->snap_pending=0;
            }
            if(rally_mirror_on && !battle)rally_host_camera_update(&rally_rear_camera,&drive,0,draw_time.step);
        }
        camera point;path_at(&route,at,0,&point);
        if(g_ncar && !drive_mode) {
            scene_object *o=&g_car[0];o->x=point.x;o->y=point.y;o->z=point.z;
            o->yaw=point.yaw+(float)M_PI*.5f;
            float z,pitch,roll;
            if(car_ground(&vehicle,o->x,o->y,o->z,o->yaw,&z,&pitch,&roll)){o->z=z;o->pitch=pitch;o->roll=roll;}
        }
        camera cam=point;
        cam.x-=cosf(point.yaw+orbit)*2500.f;cam.y-=sinf(point.yaw+orbit)*2500.f;cam.z+=eye;
        cam.yaw=point.yaw+orbit;cam.pitch=-atan2f(eye-250.f,2500.f);cam.roll=0;
        if(drive_mode) {
            scene_object *o=&g_car[0];
            float alpha=shot || paused || timed?1.f:(float)(accumulator/.04);
            rally_scene_actor(o,&drive,alpha);
            o->phase=(int)drive.shown_look;
            rally_scene_car_pose(&rally_pose,&drive);
            cam=rally_scene_camera(&chase,alpha);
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
        mesh_animate_all(rally_session_on?(int)((double)*mesh_phase*65535.):shot?0:(int)(SDL_GetTicks()%3333u)*65535/3333);
        if(rally_session_on)rally_effects_show(shot || paused || timed?1.f:(float)(accumulator/.04));
        if(drive_mode){
            int actors=rally_session_on?rally_race_session.count+rally_attack.active:1;
            for(int i=0;i<actors;i++){
                slide[i].rate=chase.reflection_rate;
                g_car[i].rally_reflection=slide+i;
            }
        }
        g_rally_race_projection = original_projection;
        g_hide=drive_mode && chase.view==2 && !getenv("OS_RALLY_SHOT_CAMERA")?g_car+chase.trackside.followed:NULL;
        if(battle){
            float alpha=paused || timed?1.f:(float)(accumulator/.04);
            camera views[2]={cam,rally_scene_camera(&rally_second_camera,alpha)};
            rally_battle_render_views(views,&backdrop,chase.view,rally_second_camera.view);
        }else if(!demo || attract.stage>=3){
            render_frame(&cam,&backdrop);
            if(rally_session_on && drive_mode)rally_leader_mark(&rally_race_session,chase.trackside.followed);
        }
        if(rally_mirror_on && !battle && chase.view!=1){
            float alpha=shot || paused || timed?1.f:(float)(accumulator/.04);
            camera rear=rally_scene_camera(&rally_rear_camera,alpha);
            rally_render_mirror(&rear,&backdrop,&mirror_art_ready);
        }
        g_hide=NULL;
        g_rally_race_projection = RALLY_PROJECT_OFF;
        int demo_done=0;
        if(demo){
            int before=attract.stage;
            rally_attract_frame overlay=rally_attract_step(&attract,attract_step,skip_demo,credits,credit_count);

            if(getenv("OS_RALLY_ATTRACT_TRACE") && (before!=attract.stage || overlay.finish || skip_demo)){
                printf("Rally attract: track=%d frame=%d stage=%d->%d sprite=%d skip=%d end=%d entrants=%d mode=%x\n",
                       track,frames,before,attract.stage,overlay.sprite,skip_demo,overlay.finish,
                       rally_race_session.count,rally_race_session.mode);fflush(stdout);
            }
            if (overlay.finish && !os_highcolor())
                rally_attract_blank(ren,tex,"before-emblem");
            rally_attract_draw(&overlay,credits);
            const char *captures=getenv("OS_RALLY_ATTRACT_CAPTURES");
            if(captures && (overlay.finish || (demo_script && demo_script[rally_ui->script_at-1]=='P'))){
                char path[1200];snprintf(path,sizeof path,"%s/map%d-%05d-sprite%d.ppm",captures,track,frames,overlay.sprite);
                write_ppm(path);
            }
            skip_demo=0;
            demo_done=overlay.finish;
        }else if(rally_session_on){
            if(!timed)draw_time=(rally_clock_sample){dt,dt};
            if(paused)draw_time=(rally_clock_sample){0};
            /* The three solo result tables enter the master ramp after the
             * finish banner. Battle waits for both local finish flags. */
            if(!paused && !physics_error){
                unsigned finished=rally_race_session.timing[0].flags&1;
                if(battle)finished&=rally_race_session.timing[1].flags;
                if(finished && (battle || rally_solo_finish_time>=4.f)){
                    int before=rally_fx_master;
                    rally_set_fx_master(rally_result_master(before,draw_time.step));
                    if(before!=rally_fx_master && getenv("OS_RALLY_RESULT_MIX_TRACE"))
                        printf("Rally result FX: %d %a %d\n",before,draw_time.step,rally_fx_master);
                }
            }
            rally_present_hud(chase.view,chase.trackside.followed,chase.easing[50],draw_time,paused && !pause_screen.active,physics_error,pause_screen.active);
        }
        if(pause_screen.active){
            if(!pause_screen.player){
                int amount=(int)(32767.*rally_race_session.time.step);
                rally_set_fx_master(rally_master_step(rally_fx_master,0,amount));
            }
            snd_render(timed?ticks*.01f:dt);
        }
        if(pause_screen.active)rally_pause_paint(&pause_screen,rally_ui->volume,(Uint32)race_ticks);
        if(shot){write_ppm(shot);if(trace)fclose(trace);if(rally_world_log){fclose(rally_world_log);rally_world_log=NULL;}rally_host_close();glide_close();return 0;}
        if(tex){show_picture(tex);SDL_RenderClear(ren);SDL_RenderCopy(ren,tex,NULL,NULL);SDL_RenderPresent(ren);res_started();}
        else {g_show_to_k=0;g_show_fade=1;}
        char title[200];snprintf(title,sizeof title,"OpenScreamer - Screamer Rally - CONTENT VIEWER - Track %d / Car %d - %s",track,car+1,os_gpu_backend_name(os_backend()));if(drive_mode)snprintf(title,sizeof title,"OpenScreamer - Screamer Rally - FREE DRIVE R2 - %.0f km/h - Gear %d - %s",drive.body.speed,drive.engine.gear,physics_error?"R TO RESET":paused?"PAUSED":os_gpu_backend_name(os_backend()));if(rally_session_on)snprintf(title,sizeof title,"OpenScreamer - Screamer Rally - RACE - Lap %d/%d - Pos %d/%d - %.0f km/h - %s",(rally_race_session.timing[0].laps<0?1:rally_race_session.timing[0].laps>=rally_race_session.rules.target_laps?rally_race_session.rules.target_laps:rally_race_session.timing[0].laps+1),rally_race_session.rules.target_laps,rally_race_session.place[0],rally_race_session.count,drive.body.speed,physics_error?"R TO RESET":paused?"PAUSED":(rally_race_session.timing[0].flags&1)?"FINISHED":os_gpu_backend_name(os_backend()));
        if(demo)snprintf(title,sizeof title,"OpenScreamer - Screamer Rally - Attract - %s",os_gpu_backend_name(os_backend()));
        if(win)SDL_SetWindowTitle(win,title);
        if(demo_done){
            if (!os_highcolor())
                rally_attract_blank(ren,tex,"after-emblem");
            rally_ui->attract=0;
            rally_dos_store(rally_ui->profile.scores.data+0x68,(rally_ui_attract_index(rally_ui)+1)%3);
            rally_ui->from_menu=0;
            rally_ui->name_needed=1;
            os_next(1,NULL,NULL);
            break;
        }
        if(++frames && (!getenv("OS_RALLY_BATTLE_CAPTURE") || battle) && getenv("OS_RALLY_FRAMES") && frames>=atoi(getenv("OS_RALLY_FRAMES"))){
            if(race_capture || battle_capture)write_ppm(race_capture?race_capture:battle_capture);
            if(battle_capture){
#if SDL_VERSION_ATLEAST(2,0,18)
                if(win && ren){
                    int w,h,x0,y0,x1,y1,lw,lh;
                    SDL_GetWindowSize(win,&w,&h);
                    SDL_RenderGetLogicalSize(ren,&lw,&lh);
                    SDL_RenderLogicalToWindow(ren,0,0,&x0,&y0);
                    SDL_RenderLogicalToWindow(ren,(float)lw,(float)lh,&x1,&y1);
                    printf("Rally Battle screen: frame=%dx%d window=%dx%d image=%d,%d,%d,%d\n",
                           FB_W,FB_H,w,h,x0,y0,x1-x0,y1-y0);
                }
#endif
                for(int i=0;i<2;i++){
                    const rally_drive *d=rally_race_session.car+i;
                    printf("Rally Battle view: player=%d car=%d automatic=%d entrants=%d position=%d,%d,%d frames=%u camera=%d\n",
                           i+1,rally_entrant_model[i],d->tuning.spec.automatic,rally_race_session.count,
                           d->body.position[0],d->body.position[1],d->body.position[2],d->frames,i?rally_second_camera.view:chase.view);
                }
                fflush(stdout);
            }
            running=0;
        }
    }while(running);
    if(trace)fclose(trace);if(rally_world_log){fclose(rally_world_log);rally_world_log=NULL;}rally_host_close();glide_close();return 0;
}
