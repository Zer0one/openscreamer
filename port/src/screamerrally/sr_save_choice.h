#ifndef OPENSCREAMER_SR_SAVE_CHOICE_H
#define OPENSCREAMER_SR_SAVE_CHOICE_H
#include <stdint.h>

enum { SR_CHOICE_DISK_BYTES=34048, SR_SCORE_SLOTS=15 };
typedef struct { unsigned char data[SR_CHOICE_DISK_BYTES]; } sr_choice_disk;
typedef struct { float time; char name[4]; unsigned replay,team,model; } sr_score_row;

void sr_choice_disk_init(sr_choice_disk *);
void sr_choice_disk_decode(sr_choice_disk *,const unsigned char *);
void sr_choice_disk_encode(const sr_choice_disk *,unsigned char *);
/* The lap table is independent of the total-race length setting. */
int sr_score_length_group(int category,int circuit,int length_slot);
int sr_score_group(int category,int circuit,int length_slot,int lap);
int sr_score_read(const sr_choice_disk *,int group,int row,sr_score_row *);
int sr_score_insert(sr_choice_disk *,int group,const sr_score_row *);
unsigned sr_score_free_replay(const sr_choice_disk *,int group);
#endif
