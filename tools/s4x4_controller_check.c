/* Private reference fixture: traverse original GOG/CD pages using an SDL
 * virtual controller. Four common footer rows precede Single Player (row 4).
 * Never linked into the installed runtime. */
#include "s4x4_frontend.h"
#include "dinput.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int qa_pad_instance=-1;
static SDL_Joystick *test_stick;
void qa_menu_pad(void){
 static SDL_Joystick *stick;static unsigned calls;static int stage,phase,previous=-1;
 if(!stick){
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
  int i=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,SDL_CONTROLLER_AXIS_MAX,SDL_CONTROLLER_BUTTON_MAX,0);
  stick=SDL_JoystickOpen(i);if(!stick)exit(91);test_stick=stick;qa_pad_instance=SDL_JoystickInstanceID(stick);
  SDL_JoystickSetVirtualAxis(stick,SDL_CONTROLLER_AXIS_TRIGGERLEFT,-32768);
  SDL_JoystickSetVirtualAxis(stick,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,-32768);
 }
 if(++calls>(getenv("S4X4_TEST_DRIVE")?4000u:1000u))exit(92);
 if(calls==1 && getenv("S4X4_TEST_DRIVE")){
  SDL_Event event={.type=SDL_KEYDOWN};event.key.windowID=SDL_GetWindowID(SDL_GL_GetCurrentWindow());
  event.key.keysym.sym=SDLK_F11;event.key.keysym.scancode=SDL_SCANCODE_F11;
  SDL_PushEvent(&event);
 }
 unsigned object=MEM32(S4X4_FRONTEND_OBJECT),page=object?MEM32(object+S4X4_MENU_PAGE):255,rows=object?MEM32(object+0x299f0):0;
 unsigned selection=rows && page<32?MEM8(rows+page*0x5f30+0x5efc):255;
 if((int)page!=previous){fprintf(stderr,"PAD page=%u selection=%u stage=%d calls=%u\n",page,selection,stage,calls);previous=page;}
 if(calls%12==0){
  SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_DPAD_DOWN,0);
  SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_A,0);
  SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_B,0);
  if(!phase && getenv("S4X4_TEST_DRIVE")){
   int target=page==0||page==1?4:page==2?5:page==23||page==8||page==9||page==10?1:-1;
   if(target<0)exit(93);
   SDL_JoystickSetVirtualButton(stick,selection==(unsigned)target?SDL_CONTROLLER_BUTTON_A:SDL_CONTROLLER_BUTTON_DPAD_DOWN,1);
  }else if(!phase){
   if(stage==0 && page==0){
    if(selection==4){SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_A,1);stage=1;}
    else SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_DPAD_DOWN,1);
   }else if(stage==1 && page==1){SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_B,1);stage=2;}
   else if(stage==2 && page==0){
    fprintf(stderr,"PAD original page navigation PASS calls=%u\n",calls);
    hle_post_message(MEM32(S4X4_INPUT_HWND),0x10,0,0);stage=3;
   }
  }
  phase=!phase;SDL_JoystickUpdate();
 }
}

void qa_drive_pad(void){
 if(!getenv("S4X4_TEST_DRIVE"))return;
 static unsigned frame;static float first_x,first_z,paused_x,paused_z;frame++;
 if(!test_stick)exit(94);
 SDL_JoystickSetVirtualButton(test_stick,SDL_CONTROLLER_BUTTON_A,frame<40 || (frame>=98 && frame<150));
 SDL_JoystickSetVirtualButton(test_stick,SDL_CONTROLLER_BUTTON_START,frame>=40 && frame<48);
 SDL_JoystickSetVirtualButton(test_stick,SDL_CONTROLLER_BUTTON_B,frame>=90 && frame<98);
 SDL_JoystickUpdate();s4x4_pump_input();
 unsigned vehicle=MEM32(g_esp+4),session=MEM32(S4X4_PAUSE_OBJECT);float x,z;
 memcpy(&x,hle_ptr(vehicle+0x100),4);memcpy(&z,hle_ptr(vehicle+0x108),4);
 if(frame==1){first_x=x;first_z=z;}
 if(frame==50){paused_x=x;paused_z=z;}
 if(frame==80 && (x!=paused_x || z!=paused_z || !MEM8(session+0x10abc)))exit(95);
 if(frame==120 && MEM8(session+0x10abc))exit(96);
 if(frame%20==0)fprintf(stderr,"PAD drive frame=%u pause=%u x=%.3f z=%.3f\n",frame,MEM8(session+0x10abc),x,z);
 if(frame==160){
  if(x==first_x && z==first_z)exit(97);
  if(!(SDL_GetWindowFlags(SDL_GL_GetCurrentWindow())&SDL_WINDOW_FULLSCREEN_DESKTOP))exit(98);
  fprintf(stderr,"PAD full menu-drive-pause-resume and fullscreen persistence PASS\n");
  hle_post_message(MEM32(S4X4_INPUT_HWND),0x10,0,0);
 }
}
