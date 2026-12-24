/* STARTL 0x3d838. Keep the original action indices even when a row is absent. */
#ifndef OPENSCREAMER_RALLY_PAUSE_H
#define OPENSCREAMER_RALLY_PAUSE_H

enum rally_pause_action {
    RALLY_RESUME, RALLY_RESTART, RALLY_CD_PLAYER, RALLY_LEAVE, RALLY_STAY_PAUSED
};
/* STARTL 0xa8da0 moves the current effects master towards the target. */
static inline int rally_master_step(int current,int target,int amount)
{
    if(current<target)return target-current>amount?current+amount:target;
    return current-target>amount?current-amount:target;
}
/* The result callbacks use half the pause ramp rate (STARTL 0x3b52d). */
static inline int rally_result_master(int current,float step)
{
    return rally_master_step(current,0,(int)(16383.*step));
}
typedef struct {
    int rows[4], count, selected;
} rally_pause_menu;

static inline void rally_pause_list(rally_pause_menu *menu, int championship, int cd_drive)
{
    *menu = (rally_pause_menu){0};
    menu->rows[menu->count++] = RALLY_RESUME;
    if (!championship) menu->rows[menu->count++] = RALLY_RESTART;
    if (cd_drive) menu->rows[menu->count++] = RALLY_CD_PLAYER;
    menu->rows[menu->count++] = RALLY_LEAVE;
}

static inline int rally_pause_select(rally_pause_menu *menu, int direction, int confirm, int escape)
{
    if (confirm) return menu->rows[menu->selected];
    menu->selected = (menu->selected + menu->count + direction) % menu->count;
    return escape ? RALLY_RESUME : RALLY_STAY_PAUSED;
}
#endif
