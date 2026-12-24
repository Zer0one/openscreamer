/* s2_test.h - Screamer 2's test reports: see s2_test.c */
#ifndef OPENSCREAMER_S2_TEST_H
#define OPENSCREAMER_S2_TEST_H

#include "common/view.h"

void s2_shot_report(const char *ppm, const camera *cam);
int s2_test_phys(int track);
void s2_test_run(camera *cam);
void s2_test_sprites(void);

#endif
