/* Diagnostic host for the hash-pinned GL startup experiment. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <unistd.h>
#include <CommonCrypto/CommonDigest.h>
#include "s4x4_frontend.h"
#include "dinput.h"
#include "host.h"

int s4x4_check_input(void);
int s4x4_check_display(void);
int s4x4_check_wgl(void);
int s4x4_check_music(void);
int s4x4_check_services(void);
void s4x4_register_services(void);
void s4x4_music_poll(void);
static void (*previous_yield_hook)(void);
static void frontend_yield(void)
{
    if(previous_yield_hook)previous_yield_hook();
    s4x4_window_heartbeat();
}
extern const win32hle_shim s4x4_movie_shims[], s4x4_xaudio_shims[], s4x4_sound_shims[], s4x4_gl_shims[], s4x4_wgl_shims[], s4x4_display_shims[], s4x4_window_shims[], s4x4_dinput7_shims[];

/* Called only at the real frontend's keyboard poll. Inject through the same
 * DirectInput provider the game reads. The original menu owns every change
 * of page, selection and frame. Repeated polls let press and release settle. */
void s4x4_mouse_motion(int32_t,int32_t,int32_t);
void s4x4_mouse_button(unsigned,int);
void s4x4_capture_checkpoint(void);
static unsigned polls, outside_swaps, swap_limit;
static unsigned drive_key;
static const char *drive_events;
static int expect_return, sent_driving_input;
static unsigned return_polls;
static int last_input_sent;
static int finished;
static void finish_checkpoint(void)
{
    finished=1;
    s4x4_capture_checkpoint();
    if (!getenv("S4X4_CLOSE_AT_CHECKPOINT")) exit(0);
    uint32_t hwnd=MEM32(S4X4_INPUT_HWND);
    if (!hle_is_window(hwnd)) { fprintf(stderr,"invalid close target %08x\n",hwnd); exit(74); }
    fprintf(stderr,"posting WM_CLOSE at checkpoint hwnd=%08x\n",hwnd);
    hle_post_message(hwnd,0x10,0,0);
}
void s4x4_probe_swap(void)
{
    if (finished || !last_input_sent || !swap_limit) return;
    ++outside_swaps;
    while (drive_events && *drive_events) {
        unsigned frame,scan;
        int pos=0,x,y;
        if (sscanf(drive_events,"%u:%n",&frame,&pos)!=1 || !pos) exit(64);
        if (outside_swaps<frame) break;
        const char *action=drive_events+pos;
        if ((*action=='+' || *action=='-') && sscanf(action+1,"%x",&scan)==1)
            pod_keyboard_dik(scan,*action=='+');
        else if (sscanf(action,"@%d:%d",&x,&y)==2)
            s4x4_queue_pointer(x,y);
        else if (!strncmp(action,"down",4) || !strncmp(action,"up",2))
            s4x4_mouse_button(0,*action=='d');
        else exit(64);
        sent_driving_input=1;
        fprintf(stderr,"drive input %.*s swap=%u\n",(int)strcspn(action,","),action,outside_swaps);
        const char *comma=strchr(drive_events,',');
        drive_events=comma ? comma+1 : NULL;
    }
    if (drive_key && outside_swaps==12) {
        pod_keyboard_dik(drive_key,1);
        fprintf(stderr,"drive key down %02x at swap %u\n",drive_key,outside_swaps);
    }
    if (outside_swaps<swap_limit) return;
    if (drive_key) pod_keyboard_dik(drive_key,0);
    fprintf(stderr,"post-menu checkpoint polls=%u swaps=%u\n",polls,outside_swaps);
    finish_checkpoint();
}
void s4x4_menu_poll(void)
{
    s4x4_set_menu_active(1);
    if (finished) return;
    if (s4x4_playing && !getenv("S4X4_AUTOMATED_TEST")) {
        s4x4_pump_input();
        return;
    }
    static unsigned key;
    static int mouse_phase;
    static const char *next;
    if (!polls) {
        next=getenv("S4X4_MENU_INPUT");
        const char *limit=getenv("S4X4_POST_MENU_SWAPS");
        if (limit) swap_limit=(unsigned)strtoul(limit,NULL,10);
        const char *key_value=getenv("S4X4_DRIVE_KEY");
        if (key_value) drive_key=(unsigned)strtoul(key_value,NULL,10);
        drive_events=getenv("S4X4_DRIVE_INPUT");
        expect_return=getenv("S4X4_EXPECT_RETURN")!=NULL;
    }
    if (expect_return && sent_driving_input && (!drive_events || !*drive_events)) {
        /* Let the recreated frontend present the selected page before readback. */
        if (++return_polls<16) return;
        uint32_t game=MEM32(S4X4_FRONTEND_OBJECT);
        fprintf(stderr,"return checkpoint page=%u after driving input\n",MEM32(game+S4X4_MENU_PAGE));
        finish_checkpoint();
        return;
    }
    outside_swaps=0;
    if (!next) return;
    ++polls;
    if (polls%8) return;
    uint32_t game=MEM32(S4X4_FRONTEND_OBJECT), input=g_ecx;
    unsigned page=MEM32(game+S4X4_MENU_PAGE);
    uint32_t rows=MEM32(game+0x299f0);
    unsigned selection=MEM8(rows+page*0x5f30+0x5efc);
    if (mouse_phase==1) {
        s4x4_mouse_button(0,1);
        mouse_phase=2;
        if (!*next) last_input_sent=1;
    } else if (mouse_phase==2) {
        s4x4_mouse_button(0,0);
        mouse_phase=0;
    } else if (key) {
        pod_keyboard_dik(key,0);
        key=0;
    } else if (*next) {
        const char *comma=strchr(next,',');
        size_t length=comma ? (size_t)(comma-next) : strlen(next);
        if (memchr(next,':',length)) {
            int x,y;
            if (sscanf(next,"%d:%d",&x,&y)!=2) exit(64);
            float bx,by;
            memcpy(&bx,hle_ptr(input+0x24),4);
            memcpy(&by,hle_ptr(input+0x28),4);
            int target_x=(int)((x-320)*bx/320);
            int target_y=(int)((y-240)*by/240);
            s4x4_mouse_motion(target_x-(int32_t)MEM32(input+0x1c),target_y-(int32_t)MEM32(input+0x20),0);
            fprintf(stderr,"menu mouse %d,%d guest target %d,%d\n",x,y,target_x,target_y);
            mouse_phase=1;
        } else {
            key=(unsigned)strtoul(next,NULL,16);
            pod_keyboard_dik(key,1);
            fprintf(stderr,"menu key down %02x\n",key);
        }
        next+=length+(comma!=NULL);
        if (key && !*next) last_input_sent=1;
    } else {
        fprintf(stderr,"menu checkpoint page=%u selection=%u polls=%u\n",page,selection,polls);
        finish_checkpoint();
        return;
    }
    fprintf(stderr,"menu input page=%u selection=%u mouse_phase=%d key=%02x\n",page,selection,mouse_phase,key);
}

recomp_func_t startup_lookup(uint32_t address)
{
    s4x4_window_heartbeat();
    static uint32_t exit_process;
    if(!exit_process)exit_process=hle_resolve("ExitProcess");
    if(address==exit_process)s4x4_window_report();
    /* Keep the first OS clock call visible. Per-poll logging during the
     * original splash delays otherwise writes hundreds of MB per launch. */
    static uint32_t clock_import, peek_message;
    if (!peek_message) peek_message=hle_resolve("PeekMessageA");
    if (address==peek_message) {
        s4x4_music_poll();
        if (s4x4_playing) s4x4_pump_input();
    }
    static int clock_seen;
    if (!clock_import) clock_import=hle_resolve("GetSystemTimeAsFileTime");
    if (address==clock_import && clock_seen && win32hle_trace) {
        win32hle_trace=0;
        recomp_func_t clock_fn=recomp_lookup_import(address);
        win32hle_trace=1;
        return clock_fn;
    }
    if (address==clock_import) clock_seen=1;
    recomp_func_t manual = recomp_lookup_manual(address);
    if (!manual && address != RECOMP_RETADDR && !recomp_lookup(address) && !hle_name(address)) {
        fprintf(stderr, "missing-dispatch %08x from %08x\n", address, g_cur_func);
        exit(70);
    }
    return manual;
}

/* Exercise the other-window branch of the original callback in a fresh process. */
static int check_window_services(void)
{
    uint32_t create = hle_resolve("CreateWindowExA");
    uint32_t enumerate = hle_resolve("EnumWindows");
    uint32_t enabled = hle_resolve("IsWindowEnabled");
    uint32_t spi = hle_resolve("SystemParametersInfoA");
    mach_enter();
    uint32_t window_args[12] = {0, hle_guest_strdup("STATIC"), 0, 0, 0, 0, 32, 32};
    uint32_t game = hle_call_guest(create, 12, window_args);
    window_args[8] = game;
    uint32_t owned = hle_call_guest(create, 12, window_args);
    window_args[3] = 0x40000000u; /* WS_CHILD */
    uint32_t child = hle_call_guest(create, 12, window_args);
    uint32_t context = hle_scratch(8);
    uint32_t callback_args[] = {S4X4_ENUM_CALLBACK, context};
    MEM32(context) = game;
    int ok = game && owned && child;
    for (uint32_t state = 0; state < 2 && ok; ++state) {
        MEM32(context+4) = state;
        ok = hle_call_guest(enumerate, 2, callback_args) &&
             hle_call_guest(enabled, 1, &game) && hle_call_guest(enabled, 1, &child) &&
             hle_call_guest(enabled, 1, &owned) == state;
    }
    uint32_t value = hle_scratch(4);
    for (int state = 1; state >= 0 && ok; --state) {
        uint32_t set[] = {0x61, (uint32_t)state, value, 0};
        uint32_t get[] = {0x72, 0, value, 0};
        MEM32(value) = 0xffffffff;
        ok = hle_call_guest(spi, 4, set) && hle_call_guest(spi, 4, get) &&
             MEM32(value) == (uint32_t)state;
    }
    mach_leave();
    fprintf(stderr, "window services fixture %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc != 3) return 64;
    char exe_path[PATH_MAX];
    if (!realpath(argv[1],exe_path)) { perror(argv[1]); return 66; }
    s4x4_playing=!strcmp(argv[2],"play");
    if (s4x4_playing) {
        size_t length=0;
        void *bytes=SDL_LoadFile(exe_path,&length);
        unsigned char digest[CC_SHA256_DIGEST_LENGTH];
        char hex[2*CC_SHA256_DIGEST_LENGTH+1];
        if (!bytes || length>UINT32_MAX) { SDL_free(bytes); return 66; }
        CC_SHA256(bytes,(CC_LONG)length,digest);
        SDL_free(bytes);
        for (unsigned i=0;i<sizeof digest;++i) snprintf(hex+2*i,3,"%02x",digest[i]);
        if (strcmp(hex,S4X4_EXECUTABLE_SHA256)) {
            fprintf(stderr,"This build requires the %s OpenGL executable.\n",S4X4_EDITION);
            return 65;
        }
        char game_dir[PATH_MAX];
        strcpy(game_dir,exe_path);
        char *slash=strrchr(game_dir,'/');
        if (slash) slash[1]=0;
        if (chdir(game_dir)) { perror(game_dir); return 66; }
    }
    argv[1]=exe_path;
    win32hle_register(s4x4_wgl_shims);
    win32hle_register(s4x4_gl_shims);
    win32hle_register(s4x4_sound_shims);
    win32hle_register(s4x4_xaudio_shims);
    win32hle_register(s4x4_movie_shims);
    s4x4_register_services();
    recomp_host_init();
    if(s4x4_playing){
        previous_yield_hook=recomp_yield_hook;
        recomp_yield_hook=frontend_yield;
    }
    win32hle_register(pod_dinput_shims);
    win32hle_register(s4x4_window_shims);
    win32hle_register(s4x4_display_shims);
    win32hle_register(s4x4_dinput7_shims);
    hle_set_drive('C', ".");
    hle_set_module_path(argv[1]);
    hle_set_command_line("C:\\Screamer4x4_gl.exe");
    if (!strcmp(argv[2], "strict")) return recomp_host_boot(argv[1]);
    if (!strcmp(argv[2], "services-test")) {
        if (recomp_host_boot(argv[1])) return 65;
        return s4x4_check_services();
    }
    if (!strcmp(argv[2], "music-test")) {
        if (recomp_host_boot(argv[1])) return 65;
        return s4x4_check_music();
    }
    if (!strcmp(argv[2], "wgl-test")) {
        if (recomp_host_boot(argv[1])) return 65;
        win32hle_trace=1;
        return s4x4_check_wgl();
    }
    if (!strcmp(argv[2], "display-test")) {
        if (recomp_host_boot(argv[1])) return 65;
        return s4x4_check_display();
    }
    if (!strcmp(argv[2], "input-test")) {
        if (recomp_host_boot(argv[1])) return 65;
        return s4x4_check_input();
    }
    if (!strcmp(argv[2], "window-test")) {
        if (recomp_host_boot(argv[1])) return 65;
        return check_window_services();
    }
    if ((!s4x4_playing && strcmp(argv[2], "trace")) || recomp_host_boot(argv[1])) return 65;
    win32hle_trace = !s4x4_playing;
    return (int)recomp_host_run();
}
