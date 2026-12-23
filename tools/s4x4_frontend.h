#ifndef S4X4_FRONTEND_H
#define S4X4_FRONTEND_H
#include <SDL2/SDL.h>
#include <stdint.h>

extern int s4x4_playing;
void s4x4_attach_window(SDL_Window *window, uint32_t hwnd);
void s4x4_pump_input(void);
void s4x4_window_heartbeat(void);
void s4x4_window_report(void);
void s4x4_set_menu_active(int active);
void s4x4_menu_pointer(uint32_t input);
void s4x4_queue_pointer(int x, int y);
int s4x4_test_sdl_input(uint32_t original_input);

#endif
