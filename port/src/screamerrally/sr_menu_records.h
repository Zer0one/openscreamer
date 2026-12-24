#ifndef OPENSCREAMER_SR_MENU_RECORDS_H
#define OPENSCREAMER_SR_MENU_RECORDS_H

#include "screamerrally/sr_save_choice.h"

/* STARTL 0x37944. Row and cursor are local to each visit. The first four
 * filter values occupy consecutive words in the original CHOICE block. */
typedef struct {
    int field,row,filter[4];
} sr_record_page;

void sr_records_load(sr_record_page *page,const sr_choice_disk *disk);
unsigned sr_records_event(sr_record_page *p,int event,int stadium,const sr_choice_disk *disk);
void sr_records_draw(const sr_record_page *p,const sr_choice_disk *scores,unsigned ticks);

#endif
