/* s1_race_attack.h - time attack and its ghost: see s1_race_attack.c */
#ifndef OPENSCREAMER_S1_RACE_ATTACK_H
#define OPENSCREAMER_S1_RACE_ATTACK_H

void s1_attack_init(int track);
void s1_attack_restart(void);
void s1_attack_step(void);
void s1_attack_finish(void);

struct os_state;
void s1_attack_state_list(struct os_state *io);   /* the time attack's part of Screamer's state (engine/state.h) */

#endif
