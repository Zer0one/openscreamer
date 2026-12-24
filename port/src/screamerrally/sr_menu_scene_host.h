#ifndef OPENSCREAMER_SR_MENU_SCENE_HOST_H
#define OPENSCREAMER_SR_MENU_SCENE_HOST_H

#include "screamerrally/sr_menu_scene.h"
#include "screamerrally/sr_menu_state.h"

extern int rally_room_ready,rally_room_team,rally_room_page,rally_room_selected,rally_room_eye[3];
extern float rally_icon_angle[5],rally_map_phase;
extern rally_car_selector rally_selector;
extern float rally_cup_camera_z,rally_cup_heading_y,rally_cup_caption_y;
extern const char *rally_active_palette;
extern float rally_room_look[2],rally_room_orbit,rally_garage_height,rally_garage_banner;
extern float rally_name_heading_y,rally_name_heading_decay;

int rally_room_init(int team);
int rally_room_draw(int page,int selection,const rally_choice*choice,float dt,int departing,float exit_opacity);
int rally_room_name_release(void);
int rally_room_name_draw(const rally_name_entry*name,float dt,int leaving);

#endif
