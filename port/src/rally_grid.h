#ifndef OS_RALLY_GRID_H
#define OS_RALLY_GRID_H
/* Original local roster/grid, caller-owned and frontend independent.
 * Original mode IDs: championship 0, Arcade 1, Time Attack 2, Battle 3. */
#ifdef __cplusplus
extern "C" {
#endif
int rally_roster_models(int models[6],int selected,int mode,int league,int fifth_unlocked,int original_difficulty);
int rally_attack_position(int position[2],float anchor_x,float anchor_z,float heading,int side);
int rally_grid_position(int position[2],float anchor_x,float anchor_z,float heading,int slot);
#ifdef __cplusplus
}
#endif
#endif
