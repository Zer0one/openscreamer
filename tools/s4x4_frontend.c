/* Cocoa/SDL presentation only. Guest DirectInput and the original renderer
 * remain shared with the diagnostic host and independent of this frontend. */
#include "s4x4_frontend.h"
#include "dinput.h"
#include "input_sdl.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

void s4x4_mouse_motion(int32_t x,int32_t y,int32_t wheel);
void s4x4_mouse_button(unsigned index,int down);

void s4x4_cocoa_pointer_window(SDL_Window *window);
void s4x4_cocoa_click(const SDL_MouseButtonEvent *event,int *x,int *y);

int s4x4_playing;
static SDL_Window *drawable;
static uint32_t owner;
static int pointer_x,pointer_y,pointer_pending;
static SDL_GameController *gamepad;
static SDL_JoystickID fixture_instance=-1;
static int menu_active=1, focused=1;
static SDL_threadID window_thread;
static Uint64 last_window_pump,max_window_gap;
static Uint64 pad_time;
static uint8_t physical_keys[SDL_NUM_SCANCODES],pad_keys[SDL_NUM_SCANCODES];
static uint8_t physical_buttons[4];
static int pad_click,pad_back,pause_held,previous_pad_mode=-1;
static float pointer_fraction_x,pointer_fraction_y;

static void key_source(SDL_Scancode scan,int down,int from_pad)
{
    if(scan<=SDL_SCANCODE_UNKNOWN || scan>=SDL_NUM_SCANCODES)return;
    int previous=physical_keys[scan] || pad_keys[scan];
    (from_pad?pad_keys:physical_keys)[scan]=down!=0;
    int current=physical_keys[scan] || pad_keys[scan];
    if(previous!=current)pod_keyboard_key(scan,current);
}

static void mouse_source(unsigned button,int down,int from_pad)
{
    int previous=physical_buttons[button] || (button==0 && pad_click);
    if(from_pad)pad_click=down;
    else physical_buttons[button]=down;
    int current=physical_buttons[button] || (button==0 && pad_click);
    if(previous!=current)s4x4_mouse_button(button,current);
}

static void release_pad(void)
{
    for(int scan=0;scan<SDL_NUM_SCANCODES;scan++)
        if(pad_keys[scan])key_source((SDL_Scancode)scan,0,1);
    mouse_source(0,0,1);
    pad_back=0;
}

void s4x4_set_menu_active(int active)
{
    if(menu_active==active)return;
    if(getenv("S4X4_INPUT_TRACE"))fprintf(stderr,"controller context menu=%d\n",active);
    release_pad();
    menu_active=active;
    pad_time=SDL_GetTicks64();
}

static int pad_button(SDL_GameControllerButton button)
{
    return SDL_GameControllerGetButton(gamepad,button);
}

static float pad_axis(SDL_GameControllerAxis axis)
{
    float value=SDL_GameControllerGetAxis(gamepad,axis)/32768.0f;
    return fabsf(value)<0.23f?0:value;
}

static void poll_gamepad(void)
{
    if(!s4x4_playing && !getenv("S4X4_AUTOMATED_TEST"))return;
    if(!SDL_WasInit(SDL_INIT_GAMECONTROLLER) && SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER))return;
    if(gamepad && !SDL_GameControllerGetAttached(gamepad)){
        release_pad();
        SDL_GameControllerClose(gamepad);
        gamepad=NULL;
    }
    for(int i=0;!gamepad && i<SDL_NumJoysticks();i++){
        if(fixture_instance>=0 && SDL_JoystickGetDeviceInstanceID(i)!=fixture_instance)continue;
        if(!SDL_IsGameController(i))continue;
        gamepad=SDL_GameControllerOpen(i);
        if(gamepad)fprintf(stderr,"gamepad connected name=%s instance=%d\n",
            SDL_GameControllerName(gamepad),SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(gamepad)));
    }
    if(gamepad)SDL_GameControllerUpdate();
    Uint64 now=SDL_GetTicks64();
    float seconds=pad_time?fminf((now-pad_time)/1000.0f,0.05f):0;
    pad_time=now;
    if(gamepad && getenv("S4X4_INPUT_TRACE")){
        static int previous_focus=-1,previous_a=-1;
        int a=SDL_GameControllerGetButton(gamepad,SDL_CONTROLLER_BUTTON_A);
        if(previous_focus!=focused || previous_a!=a){
            fprintf(stderr,"gamepad focus=%d A=%d menu=%d\n",focused,a,menu_active);
            previous_focus=focused;previous_a=a;
        }
    }
    if(!gamepad || !focused)return;
    uint32_t session=MEM32(S4X4_PAUSE_OBJECT);
    int paused=!menu_active && session && MEM8(session+0x10abc);
    int ui=menu_active || paused;
    if(previous_pad_mode!=ui){release_pad();previous_pad_mode=ui;}
    int pause=(!ui || paused) && (pad_button(SDL_CONTROLLER_BUTTON_START) ||
        pad_button(SDL_CONTROLLER_BUTTON_BACK) || (paused && pad_button(SDL_CONTROLLER_BUTTON_B)));
    if(pause!=pause_held)key_source(SDL_SCANCODE_ESCAPE,pause,1);
    pause_held=pause;
    int left=pad_button(SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    int right=pad_button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    int up=pad_button(SDL_CONTROLLER_BUTTON_DPAD_UP);
    int down=pad_button(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    float horizontal=pad_axis(SDL_CONTROLLER_AXIS_LEFTX);
    float vertical=pad_axis(SDL_CONTROLLER_AXIS_LEFTY);
    if(ui){
        /* Original frontend 0x493e50/0x47bc10 already owns arrow navigation
         * and Return. Moving its mouse cursor made the common pad controls
         * behave differently from the other games in the launcher. */
        key_source(SDL_SCANCODE_LEFT,!paused && (left || horizontal<0),1);
        key_source(SDL_SCANCODE_RIGHT,!paused && (right || horizontal>0),1);
        key_source(SDL_SCANCODE_UP,!paused && (up || vertical<0),1);
        key_source(SDL_SCANCODE_DOWN,!paused && (down || vertical>0),1);
        key_source(SDL_SCANCODE_RETURN,!paused && (pad_button(SDL_CONTROLLER_BUTTON_A) ||
            pad_button(SDL_CONTROLLER_BUTTON_START)),1);
        /* Right stick keeps pointer access for the original custom dialogs. */
        if(paused){horizontal=left?-1:right?1:horizontal;vertical=up?-1:down?1:vertical;}
        else {horizontal=pad_axis(SDL_CONTROLLER_AXIS_RIGHTX);vertical=pad_axis(SDL_CONTROLLER_AXIS_RIGHTY);}
        int back=!paused && (pad_button(SDL_CONTROLLER_BUTTON_B) || pad_button(SDL_CONTROLLER_BUTTON_BACK));
        int w,h;SDL_GetWindowSize(drawable,&w,&h);
        if(horizontal || vertical){
            pointer_fraction_x+=horizontal*seconds*w;
            pointer_fraction_y+=vertical*seconds*h;
            int dx=(int)pointer_fraction_x,dy=(int)pointer_fraction_y;
            pointer_fraction_x-=dx;pointer_fraction_y-=dy;
            pointer_x=(int)fmaxf(0,fminf(w-1,pointer_x+dx));
            pointer_y=(int)fmaxf(0,fminf(h-1,pointer_y+dy));
            s4x4_queue_pointer(pointer_x,pointer_y);
        }
        if(back && !pad_back)s4x4_queue_pointer(w*145/640,h*438/480);
        mouse_source(0,pad_button(SDL_CONTROLLER_BUTTON_X)||back||
            (paused && pad_button(SDL_CONTROLLER_BUTTON_A)),1);
        pad_back=back;
    }else{
        key_source(SDL_SCANCODE_LEFT,left || horizontal<0,1);
        key_source(SDL_SCANCODE_RIGHT,right || horizontal>0,1);
        key_source(SDL_SCANCODE_UP,up || pad_button(SDL_CONTROLLER_BUTTON_A) || pad_axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>0,1);
        key_source(SDL_SCANCODE_DOWN,down || pad_button(SDL_CONTROLLER_BUTTON_B) || pad_axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT)>0,1);
        key_source(SDL_SCANCODE_SPACE,pad_button(SDL_CONTROLLER_BUTTON_X),1);
        key_source(SDL_SCANCODE_RETURN,pad_button(SDL_CONTROLLER_BUTTON_Y),1);
        key_source(SDL_SCANCODE_Q,pad_button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER),1);
        key_source(SDL_SCANCODE_A,pad_button(SDL_CONTROLLER_BUTTON_LEFTSHOULDER),1);
        key_source(SDL_SCANCODE_W,pad_button(SDL_CONTROLLER_BUTTON_LEFTSTICK),1);
        key_source(SDL_SCANCODE_D,pad_button(SDL_CONTROLLER_BUTTON_RIGHTSTICK),1);
    }
}

void s4x4_queue_pointer(int x, int y)
{
    pointer_x=x;
    pointer_y=y;
    pointer_pending=1;
}

static void release_input(void)
{
    pod_keyboard_release();
    memset(physical_keys,0,sizeof physical_keys);
    memset(pad_keys,0,sizeof pad_keys);
    memset(physical_buttons,0,sizeof physical_buttons);
    for (unsigned i=0;i<4;++i) s4x4_mouse_button(i,0);
    pad_click=pad_back=pause_held=0;
    pointer_fraction_x=pointer_fraction_y=0;
    pointer_pending=0;
}

void s4x4_attach_window(SDL_Window *window,uint32_t hwnd)
{
    s4x4_window_report();
    release_input();
    if(gamepad){SDL_GameControllerClose(gamepad);gamepad=NULL;}
    focused=1;
    pad_time=0;
    SDL_GetMouseState(&pointer_x,&pointer_y);
    if (s4x4_playing) s4x4_cocoa_pointer_window(window);
    drawable=window;
    owner=hwnd;
    window_thread=SDL_ThreadID();
    last_window_pump=SDL_GetTicks64();max_window_gap=0;
}

void s4x4_window_report(void)
{
    if(drawable && getenv("S4X4_EVENT_TRACE"))
        fprintf(stderr,"4x4 window event maximum gap=%llu ms fullscreen=%d\n",
            (unsigned long long)max_window_gap,
            !!(SDL_GetWindowFlags(drawable)&SDL_WINDOW_FULLSCREEN_DESKTOP));
}

/* Loading geometry/textures can run many translated loops between input
 * reads or swaps. Service Cocoa here without consuming SDL input or calling
 * a guest window procedure from inside a loader. Only the window thread may
 * pump the native application. Other frontends do not compile this module. */
void s4x4_window_heartbeat(void)
{
    static int pumping;
    if(!s4x4_playing || !drawable || pumping || SDL_ThreadID()!=window_thread)return;
    Uint64 now=SDL_GetTicks64(),gap=now-last_window_pump;
    if(gap<16)return;
    if(gap>max_window_gap)max_window_gap=gap;
    if(gap>1000 && getenv("S4X4_EVENT_TRACE"))
        fprintf(stderr,"4x4 native event gap=%llu ms\n",(unsigned long long)gap);
    last_window_pump=now;
    pumping=1;SDL_PumpEvents();pumping=0;
}

/* The frontend's cursor lives in guest coordinates. The engine scales
 * DirectInput deltas against its own bounds and performs the hit test. */
void s4x4_menu_pointer(uint32_t input)
{
    if (!drawable || !pointer_pending) return;
    int w,h;
    SDL_GetWindowSize(drawable,&w,&h);
    if (w<=0 || h<=0) return;
    float bx,by;
    memcpy(&bx,hle_ptr(input+0x24),sizeof bx);
    memcpy(&by,hle_ptr(input+0x28),sizeof by);
    int target_x=(int)((2.0f*pointer_x/w-1.0f)*bx);
    int target_y=(int)((2.0f*pointer_y/h-1.0f)*by);
    if (getenv("S4X4_INPUT_TRACE"))
        fprintf(stderr,"pointer %d,%d / %dx%d -> %d,%d (was %d,%d)\n",pointer_x,pointer_y,w,h,
                target_x,target_y,(int32_t)MEM32(input+0x1c),(int32_t)MEM32(input+0x20));
    s4x4_mouse_motion(target_x-(int32_t)MEM32(input+0x1c),
                      target_y-(int32_t)MEM32(input+0x20),0);
    pointer_pending=0;
}

static void handle_event(const SDL_Event *ev)
{
    if (!drawable) return;
    uint32_t id=SDL_GetWindowID(drawable);
    switch (ev->type) {
    case SDL_QUIT:
        hle_post_message(owner,0x10,0,0);
        break;
    case SDL_WINDOWEVENT:
        if (ev->window.windowID!=id) break;
        if (ev->window.event==SDL_WINDOWEVENT_FOCUS_LOST) {release_input();focused=0;}
        if (ev->window.event==SDL_WINDOWEVENT_FOCUS_GAINED) focused=1;
        if (ev->window.event==SDL_WINDOWEVENT_CLOSE) hle_post_message(owner,0x10,0,0);
        break;
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        if (ev->key.windowID==id && (ev->key.keysym.sym==SDLK_F11 ||
            (ev->key.keysym.sym==SDLK_RETURN && (ev->key.keysym.mod & (KMOD_ALT|KMOD_GUI))))) {
            if(ev->type==SDL_KEYDOWN && !ev->key.repeat){
                Uint32 flags=SDL_GetWindowFlags(drawable);
                int status=SDL_SetWindowFullscreen(drawable,flags&SDL_WINDOW_FULLSCREEN_DESKTOP?0:SDL_WINDOW_FULLSCREEN_DESKTOP);
                if(!status)setenv("S4X4_FULLSCREEN",
                    SDL_GetWindowFlags(drawable)&SDL_WINDOW_FULLSCREEN_DESKTOP?"1":"0",1);
                fprintf(stderr,"4x4 fullscreen=%d status=%d%s%s\n",
                    !!(SDL_GetWindowFlags(drawable)&SDL_WINDOW_FULLSCREEN_DESKTOP),status,
                    status?" error=":"",status?SDL_GetError():"");
            }
            /* Neither repeat events nor releases leak a host shortcut into
             * the original DirectInput keyboard (Return also recovers cars). */
            break;
        }
        if (ev->key.windowID==id && !ev->key.repeat)
            key_source(ev->key.keysym.scancode,ev->type==SDL_KEYDOWN,0);
        break;
    case SDL_MOUSEMOTION:
        if (ev->motion.windowID==id) {
            s4x4_queue_pointer(ev->motion.x,ev->motion.y);
        }
        break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP: {
        if (ev->button.windowID!=id) break;
        s4x4_cocoa_click(&ev->button,&pointer_x,&pointer_y);
        if (getenv("S4X4_INPUT_TRACE"))
            fprintf(stderr,"button %u down=%d at %d,%d\n",ev->button.button,
                    ev->type==SDL_MOUSEBUTTONDOWN,pointer_x,pointer_y);
        const unsigned buttons[]={SDL_BUTTON_LEFT,SDL_BUTTON_RIGHT,SDL_BUTTON_MIDDLE,SDL_BUTTON_X1};
        for (unsigned i=0;i<sizeof buttons/sizeof buttons[0];++i)
            if (ev->button.button==buttons[i]) mouse_source(i,ev->type==SDL_MOUSEBUTTONDOWN,0);
        pointer_pending=1;
        break;
    }
    case SDL_MOUSEWHEEL:
        if (ev->wheel.windowID==id)
            s4x4_mouse_motion(0,0,120*ev->wheel.y*(ev->wheel.direction==SDL_MOUSEWHEEL_FLIPPED?-1:1));
        break;
    }
}

void s4x4_pump_input(void)
{
    if (!drawable) return;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) handle_event(&ev);
    Uint64 now=SDL_GetTicks64();
    if(now-last_window_pump>max_window_gap)max_window_gap=now-last_window_pump;
    last_window_pump=now;
    poll_gamepad();
}

static int test_gamepad(uint32_t input)
{
    /* The fixture window is hidden and may run while the desktop is locked. */
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
    if(SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER))return 0;
    int index=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,
        SDL_CONTROLLER_AXIS_MAX,SDL_CONTROLLER_BUTTON_MAX,0);
    if(index<0)return 0;
    if(gamepad)SDL_GameControllerClose(gamepad);
    gamepad=SDL_GameControllerOpen(index);
    if(!gamepad){SDL_JoystickDetachVirtual(index);return 0;}
    SDL_Joystick *stick=SDL_GameControllerGetJoystick(gamepad);
    fixture_instance=SDL_JoystickInstanceID(stick);
    SDL_JoystickSetVirtualAxis(stick,SDL_CONTROLLER_AXIS_TRIGGERLEFT,-32768);
    SDL_JoystickSetVirtualAxis(stick,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,-32768);
    int playing=s4x4_playing;
    s4x4_playing=1;
    focused=1;
    s4x4_set_menu_active(0);
    SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_A,1);
    SDL_JoystickUpdate();
    s4x4_pump_input();
    g_ecx=input;hle_call_guest(S4X4_INPUT_KEYBOARD,0,NULL);
    int ok=MEM8(input+0x2c+0xc8)==0x80;
    fprintf(stderr,"pad fixture acceleration=%u rawA=%d focused=%d mode=%d\n",MEM8(input+0x2c+0xc8),pad_button(SDL_CONTROLLER_BUTTON_A),focused,menu_active);
    key_source(SDL_SCANCODE_UP,1,0);
    SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_A,0);
    SDL_JoystickUpdate();s4x4_pump_input();
    g_ecx=input;hle_call_guest(S4X4_INPUT_KEYBOARD,0,NULL);
    ok=ok && MEM8(input+0x2c+0xc8)==0x80;
    fprintf(stderr,"pad fixture shared-up=%u\n",MEM8(input+0x2c+0xc8));
    key_source(SDL_SCANCODE_UP,0,0);
    SDL_JoystickSetVirtualAxis(stick,SDL_CONTROLLER_AXIS_LEFTX,-30000);
    SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_START,1);
    SDL_JoystickUpdate();s4x4_pump_input();
    g_ecx=input;hle_call_guest(S4X4_INPUT_KEYBOARD,0,NULL);
    ok=ok && MEM8(input+0x2c+0xcb)==0x80 && MEM8(input+0x2c+1)==0x80;
    fprintf(stderr,"pad fixture left=%u pause=%u\n",MEM8(input+0x2c+0xcb),MEM8(input+0x2c+1));
    /* Isolate the original pause byte while checking a held Start button. */
    uint32_t saved_session=MEM32(S4X4_PAUSE_OBJECT);
    uint32_t fixture_session=hle_va(hle_alloc(0x10ac0));
    MEM32(S4X4_PAUSE_OBJECT)=fixture_session;
    MEM8(fixture_session+0x10abc)=1;
    s4x4_pump_input();
    g_ecx=input;hle_call_guest(S4X4_INPUT_KEYBOARD,0,NULL);
    ok=ok && !MEM8(input+0x2c+1) && !MEM8(input+0x2c+0xcb);
    SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_START,0);
    SDL_JoystickUpdate();s4x4_pump_input();
    SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_START,1);
    SDL_JoystickUpdate();s4x4_pump_input();
    g_ecx=input;hle_call_guest(S4X4_INPUT_KEYBOARD,0,NULL);
    ok=ok && MEM8(input+0x2c+1)==0x80;
    MEM8(fixture_session+0x10abc)=0;
    s4x4_pump_input();
    g_ecx=input;hle_call_guest(S4X4_INPUT_KEYBOARD,0,NULL);
    ok=ok && !MEM8(input+0x2c+1);
    MEM32(S4X4_PAUSE_OBJECT)=saved_session;
    hle_heap_free(hle_ptr(fixture_session));
    fprintf(stderr,"pad fixture held Start and resume %s\n",ok?"PASS":"FAIL");
    release_input();focused=0;
    s4x4_pump_input();
    g_ecx=input;hle_call_guest(S4X4_INPUT_KEYBOARD,0,NULL);
    ok=ok && !MEM8(input+0x2c+0xcb) && !MEM8(input+0x2c+1);
    fprintf(stderr,"pad fixture focus-left=%u focus-pause=%u\n",MEM8(input+0x2c+0xcb),MEM8(input+0x2c+1));
    focused=1;
    s4x4_set_menu_active(1);
    SDL_JoystickSetVirtualAxis(stick,SDL_CONTROLLER_AXIS_LEFTX,0);
    SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_START,0);
    SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_A,1);
    SDL_JoystickUpdate();s4x4_pump_input();
    g_ecx=input;hle_call_guest(S4X4_INPUT_KEYBOARD,0,NULL);
    g_ecx=input;hle_call_guest(S4X4_INPUT_MOUSE,0,NULL);
    ok=ok && MEM8(input+0x2c+0x1c)==0x80 && !MEM32(input+0x18);
    fprintf(stderr,"pad fixture native accept=%u mouse=%u\n",MEM8(input+0x2c+0x1c),MEM32(input+0x18));
    SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_A,0);
    SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_DPAD_DOWN,1);
    SDL_JoystickUpdate();s4x4_pump_input();
    g_ecx=input;hle_call_guest(S4X4_INPUT_KEYBOARD,0,NULL);
    ok=ok && MEM8(input+0x2c+0xd0)==0x80 && !MEM8(input+0x2c+0x1c);
    SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_DPAD_DOWN,0);
    SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_B,1);
    SDL_JoystickUpdate();s4x4_pump_input();
    s4x4_menu_pointer(input);
    g_ecx=input;hle_call_guest(S4X4_INPUT_MOUSE,0,NULL);
    ok=ok && MEM32(input+0x18)==1 &&
        (int32_t)MEM32(input+0x1c)<0 && (int32_t)MEM32(input+0x20)>0;
    fprintf(stderr,"pad fixture back=%u cursor=%d,%d\n",MEM32(input+0x18),(int32_t)MEM32(input+0x1c),(int32_t)MEM32(input+0x20));
    s4x4_set_menu_active(0);
    SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_A,1);
    SDL_JoystickUpdate();s4x4_pump_input();
    key_source(SDL_SCANCODE_UP,1,0);
    SDL_JoystickDetachVirtual(index);
    s4x4_pump_input();
    g_ecx=input;hle_call_guest(S4X4_INPUT_KEYBOARD,0,NULL);
    ok=ok && MEM8(input+0x2c+0xc8)==0x80 && !MEM8(input+0x2c+0xd0);
    fprintf(stderr,"pad fixture unplug-up=%u unplug-down=%u\n",MEM8(input+0x2c+0xc8),MEM8(input+0x2c+0xd0));
    key_source(SDL_SCANCODE_UP,0,0);
    s4x4_playing=playing;
    fixture_instance=-1;
    s4x4_set_menu_active(1);
    fprintf(stderr,"SDL virtual gamepad, shared keys, focus, mouse and unplug %s\n",ok?"PASS":"FAIL");
    return ok;
}

/* Exercise the event queue and original input readers using a real SDL
 * window. This fixture does not depend on a physical keyboard or mouse. */
int s4x4_test_sdl_input(uint32_t input)
{
    if (SDL_InitSubSystem(SDL_INIT_VIDEO)<0) return 0;
    SDL_Window *window=SDL_CreateWindow("Screamer 4x4 input test",0,0,640,480,SDL_WINDOW_HIDDEN);
    if (!window) { SDL_QuitSubSystem(SDL_INIT_VIDEO); return 0; }
    uint32_t id=SDL_GetWindowID(window);
    s4x4_attach_window(window,MEM32(S4X4_INPUT_HWND));
    SDL_Event motion={.type=SDL_MOUSEMOTION},button={.type=SDL_MOUSEBUTTONDOWN},key={.type=SDL_KEYDOWN};
    motion.motion.windowID=id; motion.motion.x=480; motion.motion.y=120;
    button.button.windowID=id; button.button.x=480; button.button.y=120; button.button.button=SDL_BUTTON_LEFT;
    key.key.windowID=id; key.key.keysym.scancode=SDL_SCANCODE_UP;
    int ok=SDL_PushEvent(&motion)==1 && SDL_PushEvent(&button)==1 && SDL_PushEvent(&key)==1;
    s4x4_pump_input();
    s4x4_menu_pointer(input);
    g_ecx=input;
    ok=ok && (hle_call_guest(S4X4_INPUT_KEYBOARD,0,NULL)&255)==0xc8;
    g_ecx=input; hle_call_guest(S4X4_INPUT_MOUSE,0,NULL);
    ok=ok && MEM32(input+0x18)==1 && (int32_t)MEM32(input+0x1c)==500 && (int32_t)MEM32(input+0x20)==-500;
    SDL_Event lost={.type=SDL_WINDOWEVENT};
    lost.window.windowID=id; lost.window.event=SDL_WINDOWEVENT_FOCUS_LOST;
    ok=ok && SDL_PushEvent(&lost)==1;
    s4x4_pump_input();
    g_ecx=input; hle_call_guest(S4X4_INPUT_KEYBOARD,0,NULL);
    g_ecx=input; hle_call_guest(S4X4_INPUT_MOUSE,0,NULL);
    ok=ok && !MEM32(input+0x18) && !MEM8(input+0x2c+0xc8);
    ok=ok && test_gamepad(input);
    const SDL_Keycode shortcut[]={SDLK_F11,SDLK_F11,SDLK_RETURN,SDLK_RETURN};
    const SDL_Keymod modifiers[]={KMOD_NONE,KMOD_GUI,KMOD_ALT,KMOD_GUI};
    for(unsigned i=0;i<sizeof shortcut/sizeof shortcut[0];i++){
        SDL_Event toggle={.type=SDL_KEYDOWN};
        toggle.key.windowID=id;
        toggle.key.keysym.sym=shortcut[i];
        toggle.key.keysym.scancode=SDL_GetScancodeFromKey(shortcut[i]);
        toggle.key.keysym.mod=modifiers[i];
        ok=ok && SDL_PushEvent(&toggle)==1;
        s4x4_pump_input();
        ok=ok && (SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN_DESKTOP)!=0;
        ok=ok && getenv("S4X4_FULLSCREEN") && !strcmp(getenv("S4X4_FULLSCREEN"),"1");
        toggle.key.repeat=1;
        ok=ok && SDL_PushEvent(&toggle)==1;
        s4x4_pump_input();
        ok=ok && (SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN_DESKTOP)!=0;
        toggle.type=SDL_KEYUP;toggle.key.repeat=0;
        ok=ok && SDL_PushEvent(&toggle)==1;
        s4x4_pump_input();
        g_ecx=input;hle_call_guest(S4X4_INPUT_KEYBOARD,0,NULL);
        ok=ok && !MEM8(input+0x2c+0x57) && !MEM8(input+0x2c+0x1c);
        toggle.type=SDL_KEYDOWN;
        ok=ok && SDL_PushEvent(&toggle)==1;
        s4x4_pump_input();
        ok=ok && !(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN_DESKTOP);
        ok=ok && !strcmp(getenv("S4X4_FULLSCREEN"),"0");
    }
    fprintf(stderr,"SDL fullscreen round-trip %s\n",ok?"PASS":"FAIL");
    s4x4_attach_window(NULL,0);
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return ok;
}
