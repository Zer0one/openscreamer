/* STARTL 0x3d838. Keep the original action indices even when a row is absent. */
#ifndef OPENSCREAMER_SR_PAUSE_H
#define OPENSCREAMER_SR_PAUSE_H

enum sr_pause_action {
    SR_RESUME, SR_RESTART, SR_CD_PLAYER, SR_LEAVE, SR_STAY_PAUSED
};
/* STARTL 0xa8da0 moves the current effects master towards the target. */
static inline int sr_master_step(int current,int target,int amount)
{
    if(current<target)return target-current>amount?current+amount:target;
    return current-target>amount?current-amount:target;
}
/* The result callbacks use half the pause ramp rate (STARTL 0x3b52d). */
static inline int sr_result_master(int current,float step)
{
    return sr_master_step(current,0,(int)(16383.*step));
}
typedef struct {
    int rows[4], count, selected;
} sr_pause_menu;

static inline void sr_pause_list(sr_pause_menu *menu, int championship, int cd_drive)
{
    *menu = (sr_pause_menu){0};
    menu->rows[menu->count++] = SR_RESUME;
    if (!championship) menu->rows[menu->count++] = SR_RESTART;
    if (cd_drive) menu->rows[menu->count++] = SR_CD_PLAYER;
    menu->rows[menu->count++] = SR_LEAVE;
}

static inline int sr_pause_select(sr_pause_menu *menu, int direction, int confirm, int escape)
{
    if (confirm) return menu->rows[menu->selected];
    menu->selected = (menu->selected + menu->count + direction) % menu->count;
    return escape ? SR_RESUME : SR_STAY_PAUSED;
}
#endif
