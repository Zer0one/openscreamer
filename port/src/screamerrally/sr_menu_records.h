#ifndef OPENSCREAMER_SR_MENU_RECORDS_H
#define OPENSCREAMER_SR_MENU_RECORDS_H

#include "screamerrally/sr_save_choice.h"

/* STARTL 0x37944. Row and cursor are local to each visit. The first four
 * filter values occupy consecutive words in the original CHOICE block. */
typedef struct {
    int field,row,filter[4];
} rally_record_page;

void rally_records_load(rally_record_page *page,const rally_choice_disk *disk);
unsigned rally_records_event(rally_record_page *p,int event,int stadium,const rally_choice_disk *disk);
void rally_records_draw(const rally_record_page *p,const rally_choice_disk *scores,unsigned ticks);

#endif
