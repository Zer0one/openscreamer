#ifndef OPENSCREAMER_SR_MENU_LEAGUE_REPORT_H
#define OPENSCREAMER_SR_MENU_LEAGUE_REPORT_H

/* the standings of `count` entrants after a round; the names as the table has them */
void sr_league_report(const int points[],const char names[][4],int count,int round,int rounds,unsigned ticks);

#endif
