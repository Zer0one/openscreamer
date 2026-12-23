#ifndef OS_RALLY_MENU_SCENE_H
#define OS_RALLY_MENU_SCENE_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum {RALLY_MENU_GROUPS=3,RALLY_MENU_POINTS=15};
typedef struct {int count,eye[RALLY_MENU_POINTS][3],target[RALLY_MENU_POINTS][3];} rally_menu_group;
typedef struct {rally_menu_group group[RALLY_MENU_GROUPS];} rally_menu_layout;
/* Original GEN/P_n.MCM groups: count, eye points, target/model points.
 * Parsing and animation are caller-owned and contain no frontend or file I/O. */
typedef struct {float position[3],target[3],angle[3],turn[3],velocity[3],delay,phase;int selected,kind,flying;} rally_menu_token;
typedef struct {
 int car,yaw[5];
 unsigned ticks;
 float position[3],car_title_x,gear_title_x,gear_title_y,caption_y;
} rally_car_selector;
typedef struct {int question,answer;} rally_league_preview;
enum {RALLY_PREVIEW_STAY,RALLY_PREVIEW_GARAGE,RALLY_PREVIEW_LEAGUES};
/* Single-player part of STARTL 0x33f4c; input is the decoded DOS key mask. */
int rally_league_preview_event(rally_league_preview *,int round,unsigned key);
void rally_menu_palette565(uint16_t colours[256],const uint8_t dac[768]);
void rally_car_selector_step(rally_car_selector *,int car,int transmission,int restart,
                             int elapsed,float dt,const float ease[100]);
/* STARTL 0x3e42e. Elapsed hundredths come from the host timer. */
/* Text coordinates and spacing are logical pixels, including in high resolution.
 * A string index of -1 is the literal colon over the selected value. */
typedef void (*rally_option_text_fn)(void *,int x,int y,int string,int font,int colour);
void rally_options_draw(const int values[8],int selected,unsigned ticks,int font_height,
                        rally_option_text_fn draw,void *context);
float rally_menu_clock_step(float previous, unsigned ticks);
int rally_menu_token_step(rally_menu_token *,float step,float ease);
int rally_menu_keyboard_init(rally_menu_token [31]);
int rally_menu_keyboard_release(rally_menu_token [31],unsigned *seed);
int rally_menu_letter_replace(rally_menu_token *name,rally_menu_token *discarded,const rally_menu_token *key);
int rally_menu_layout_read(const unsigned char *,size_t,rally_menu_layout *);
int rally_menu_eye_ease(int eye[3],const int target[3],float coefficient);
int rally_menu_look(float angles[3],const int target[3],const int eye[3]);
int rally_menu_rotate(int out[3],const int point[3],float radians);
int rally_menu_lerp(int out[3],const int end[3],const int start[3],float phase);
#ifdef __cplusplus
}
#endif
#endif
