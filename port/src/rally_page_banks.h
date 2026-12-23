#ifndef RALLY_PAGE_BANKS_H
#define RALLY_PAGE_BANKS_H

/* STARTL 0x39650 and 0x39e7c. The three lists in each DOS page record
 * acquire, release on entry and release on exit, in file order. */
typedef struct {
 unsigned char acquire[12],enter_release[8],exit_release[12];
} rally_page_banks;

static const rally_page_banks *rally_banks_for_page(int page)
{
 static const rally_page_banks name={{12,1,2,3,7,4,8},{5,6,9,10},{7,4,8}};
 static const rally_page_banks main_menu={{12,1,2,3,5,8},{7},{0}};
 static const rally_page_banks garage={{12,1,2,3,5,6,8},{10,9},{0}};
 static const rally_page_banks setup={{12,1,2,3,5,6,8},{0},{0}};
 static const rally_page_banks previews={{12,1,2,3,5,9,4,8},{10,6},{4}};
 static const rally_page_banks flat={{12,1,2,3,4,8},{4,9,10},{4}};
 static const rally_page_banks cars={{12,1,2,3,4,5,6,8},{0},{4}};
 static const rally_page_banks report={{12,1,2,3,4,5,8},{9,10},{4}};
 switch(page){
  case 17:return &name;
  case 0:return &main_menu;
  case 1:case 14:case 15:case 7:return &garage;
  case 2:return &setup;
  case 9:case 11:return &previews;
  case 12:case 13:return &cars;
  case 6:case 18:case 19:return &report;
  default:return &flat;
 }
}
#endif
