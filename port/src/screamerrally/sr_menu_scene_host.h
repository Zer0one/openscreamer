#ifndef OPENSCREAMER_SR_MENU_SCENE_HOST_H
#define OPENSCREAMER_SR_MENU_SCENE_HOST_H

#include "engine/state.h"
#include "screamerrally/sr_menu_scene.h"
#include "screamerrally/sr_menu_state.h"

extern int sr_room_ready,sr_room_team,sr_room_page,sr_room_selected,sr_room_eye[3];
extern float sr_icon_angle[5],sr_map_phase;
extern sr_car_selector sr_selector;
extern float sr_cup_camera_z,sr_cup_heading_y,sr_cup_caption_y;
extern char sr_active_palette[40];       /* the palette file whose colours are shown, "" none */
extern float sr_room_look[2],sr_room_orbit,sr_garage_height,sr_garage_banner;
extern float sr_name_heading_y,sr_name_heading_decay;

int sr_room_init(int team);
/* the state: whether the room is read and whose layout it has (ahead of what a room's reading sets), and what moves in it */
void sr_menu_room_things_state(os_state *io);
void sr_menu_scene_state_list(os_state *io);
void sr_menu_slide_start(void);   /* the cars of the menu read again: their reflections begin at nought */
int sr_room_draw(int page,int selection,const sr_choice*choice,float dt,int departing,float exit_opacity);
int sr_room_name_release(void);
int sr_room_name_draw(const sr_name_entry*name,float dt,int leaving);

#endif
