#ifndef OPENSCREAMER_RALLY_CHOICE_DISK_H
#define OPENSCREAMER_RALLY_CHOICE_DISK_H
#include <stdint.h>

enum { RALLY_CHOICE_DISK_BYTES=34048, RALLY_SCORE_SLOTS=15 };
typedef struct { unsigned char data[RALLY_CHOICE_DISK_BYTES]; } rally_choice_disk;
typedef struct { float time; char name[4]; unsigned replay,team,model; } rally_score_row;

void rally_choice_disk_init(rally_choice_disk *);
void rally_choice_disk_decode(rally_choice_disk *,const unsigned char *);
void rally_choice_disk_encode(const rally_choice_disk *,unsigned char *);
/* The lap table is independent of the total-race length setting. */
int rally_score_length_group(int category,int circuit,int length_slot);
int rally_score_group(int category,int circuit,int length_slot,int lap);
int rally_score_read(const rally_choice_disk *,int group,int row,rally_score_row *);
int rally_score_insert(rally_choice_disk *,int group,const rally_score_row *);
unsigned rally_score_free_replay(const rally_choice_disk *,int group);
#endif
