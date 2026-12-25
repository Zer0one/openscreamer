/* s1_test.h - the tests of a race of Screamer: see s1_test.c */
#ifndef OPENSCREAMER_S1_TEST_H
#define OPENSCREAMER_S1_TEST_H

#include "common/path.h"
#include "common/view.h"
#include "screamer/s1_sim_drive.h"

void s1_test_views(int ddemo);
void s1_test_driver(const path *r, s1_drive_input *in);
void s1_test_crash(void);
void s1_test_lean(void);
int  s1_test_intro(void);
void s1_test_cd(void);
int  s1_test_cycle(void);
int  s1_test_log(int ddemo);
void s1_test_report(const char *ppm, const camera *cam);

struct os_state;
void s1_test_state_list(struct os_state *io);   /* the test switches' part of Screamer's state (engine/state.h) */

#endif
