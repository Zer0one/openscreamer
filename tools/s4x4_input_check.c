/* Execute 4x4's original input setup, readers, recovery and teardown on a
 * private, initialized guest object. Only the test drives synthetic events. */
#include <stdio.h>
#include "dinput.h"
#include "s4x4_frontend.h"

void s4x4_mouse_motion(int32_t, int32_t, int32_t);
void s4x4_mouse_button(unsigned, int);

static uint32_t game_call(uint32_t pc, uint32_t object)
{
    g_ecx = object;
    return hle_call_guest(pc,0,NULL);
}
static uint32_t device_call(uint32_t object, unsigned slot)
{
    return hle_call_guest(MEM32(MEM32(object)+slot*4),1,&object);
}

int s4x4_check_input(void)
{
    mach_enter();
    uint32_t create[12]={0,hle_guest_strdup("STATIC"),0,0,0,0,32,32};
    MEM32(S4X4_INPUT_HWND)=hle_call_guest(hle_resolve("CreateWindowExA"),12,create);
    uint32_t obj=hle_va(hle_alloc(0x200));
    MEM32(obj+0x24)=MEM32(obj+0x28)=0x447a0000; /* bounds of +/-1000 */
    game_call(S4X4_INPUT_INIT,obj);
    uint32_t key=MEM32(obj+0x130), mouse=MEM32(obj+0x12c);
    int ok=key && mouse;
    if (ok) ok=s4x4_test_sdl_input(obj);
    if (ok) {
        pod_keyboard_dik(0x1e,1);
        ok=(game_call(S4X4_INPUT_KEYBOARD,obj)&255)==0x1e && MEM8(obj+0x2c+0x1e)==0x80;
        pod_keyboard_dik(0x1e,0);
        game_call(S4X4_INPUT_KEYBOARD,obj);
        ok=ok && MEM8(obj+0x2c+0x1e)==0;
        s4x4_mouse_motion(7,-2,120);
        s4x4_mouse_button(0,1);
        game_call(S4X4_INPUT_MOUSE,obj);
        ok=ok && MEM32(obj+0x134)==7 && (int32_t)MEM32(obj+0x138)==-2 &&
           MEM32(obj+0x13c)==120 && MEM32(obj+0x18)==1;
        s4x4_mouse_button(0,0);
        game_call(S4X4_INPUT_MOUSE,obj);
        ok=ok && !MEM32(obj+0x134) && !MEM32(obj+0x138) &&
           !MEM32(obj+0x13c) && !MEM32(obj+0x18);
        device_call(key,8);
        device_call(mouse,8);
        game_call(S4X4_INPUT_KEYBOARD,obj);
        game_call(S4X4_INPUT_MOUSE,obj);
        pod_keyboard_dik(0x30,1);
        s4x4_mouse_motion(3,0,0);
        ok=ok && (game_call(S4X4_INPUT_KEYBOARD,obj)&255)==0x30;
        game_call(S4X4_INPUT_MOUSE,obj);
        ok=ok && MEM32(obj+0x134)==3;
        pod_keyboard_release();
        game_call(S4X4_INPUT_CLOSE,obj);
        ok=ok && !MEM32(obj) && !MEM32(obj+0x12c) && !MEM32(obj+0x130);
    }
    mach_leave();
    fprintf(stderr,"original input readers, reacquisition and release %s\n",ok?"PASS":"FAIL");
    return ok?0:1;
}
