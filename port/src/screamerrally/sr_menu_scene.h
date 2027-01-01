#ifndef OS_RALLY_MENU_SCENE_H
#define OS_RALLY_MENU_SCENE_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum {SR_MENU_GROUPS=3,SR_MENU_POINTS=15};
typedef struct {int count,eye[SR_MENU_POINTS][3],target[SR_MENU_POINTS][3];} sr_menu_group;
typedef struct {sr_menu_group group[SR_MENU_GROUPS];} sr_menu_layout;
/* Original GEN/P_n.MCM groups: count, eye points, target/model points.
 * Parsing and animation are caller-owned and contain no frontend or file I/O. */
typedef struct {float position[3],target[3],angle[3],turn[3],velocity[3],delay,phase;int selected,kind,flying;} sr_menu_token;
typedef struct {
 int car,yaw[5];
 unsigned ticks;
 float position[3],car_title_x,gear_title_x,gear_title_y,caption_y;
} sr_car_selector;
typedef struct {int question,answer;} sr_league_preview;
enum {SR_PREVIEW_STAY,SR_PREVIEW_GARAGE,SR_PREVIEW_LEAGUES};
/* Single-player part of STARTL 0x33f4c; input is the decoded DOS key mask. */
int sr_league_preview_event(sr_league_preview *,int round,unsigned key);
void sr_menu_palette565(uint16_t colours[256],const uint8_t dac[768]);
void sr_car_selector_step(sr_car_selector *,int car,int transmission,int restart,
                             int elapsed,float dt,const float ease[100]);
/* STARTL 0x3e42e. Elapsed hundredths come from the host timer. */
/* Text coordinates and spacing are logical pixels, including in high resolution.
 * A string index of -1 is the literal colon over the selected value. */
typedef void (*sr_option_text_fn)(void *,int x,int y,int string,int font,int colour);
/* values that are no line of the game's texts: the port's two details, and a row that is not shown */
enum {SR_OPTION_ULTRA=-2,SR_OPTION_ULTRA_PLUS=-3,SR_OPTION_HIDDEN=-4};
void sr_options_draw(const int values[8],int selected,unsigned ticks,int font_height,
                        sr_option_text_fn draw,void *context);
float sr_menu_clock_step(float previous, unsigned ticks);
int sr_menu_token_step(sr_menu_token *,float step,float ease);
int sr_menu_keyboard_init(sr_menu_token [31]);
int sr_menu_keyboard_release(sr_menu_token [31],unsigned *seed);
int sr_menu_letter_replace(sr_menu_token *name,sr_menu_token *discarded,const sr_menu_token *key);
int sr_menu_layout_read(const unsigned char *,size_t,sr_menu_layout *);
int sr_menu_eye_ease(int eye[3],const int target[3],float coefficient);
int sr_menu_look(float angles[3],const int target[3],const int eye[3]);
int sr_menu_rotate(int out[3],const int point[3],float radians);
int sr_menu_lerp(int out[3],const int end[3],const int start[3],float phase);
#ifdef __cplusplus
}
#endif
#endif
