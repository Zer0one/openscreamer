#undef NDEBUG
#include <assert.h>
#include <string.h>
#include <math.h>
#include "screamerrally/sr_menu_state.h"
int main(void){sr_profile p,q;sr_profile_init(&p);assert(sr_profile_valid(&p));unsigned char bytes[SR_PROFILE_BYTES];assert(sr_profile_encode(&p,bytes,sizeof bytes));assert(sr_profile_decode(&q,bytes,sizeof bytes));assert(!memcmp(&p,&q,sizeof p));sr_profile saved=q;bytes[900]^=1;assert(!sr_profile_decode(&q,bytes,sizeof bytes));assert(!memcmp(&q,&saved,sizeof q));assert(!sr_profile_decode(&q,bytes,16));
 int win[6]={1,2,3,4,5,6},lose[6]={6,1,2,3,4,5},invalid[6]={1,2,3,4,5,5};assert(!sr_championship_start(&p,1,1));
 for(int league=0;league<4;league++){assert(sr_championship_start(&p,league,123));for(int round=0;round<sr_league[league][0];round++){sr_choice a,b;assert(sr_championship_next(&p,&a));assert(sr_championship_next(&p,&b));assert(!memcmp(&a,&b,sizeof a));assert(a.track==sr_track_order[round]+1);saved=p;assert(!sr_championship_result(&p,invalid));assert(!memcmp(&p,&saved,sizeof p));assert(sr_profile_encode(&p,bytes,sizeof bytes));assert(sr_profile_decode(&p,bytes,sizeof bytes));assert(sr_championship_result(&p,win)==(round+1==sr_league[league][0]?2:1));}assert(!sr_championship_result(&p,win));if(league==3)assert(!p.fifth[0] && p.open_tracks==6);assert(sr_championship_collect_prize(&p));assert(p.championship.points[3]==sr_league[league][0]);}assert(p.championship.points[4]==0 && p.championship.points[5]==0);assert(p.fifth[0] && !p.fifth[1] && p.open_tracks==7);
 /* Repair an already collected final prize from an older standalone save. */
 p.open_tracks=6;
 assert(sr_profile_encode(&p,bytes,sizeof bytes));
 assert(sr_profile_decode(&q,bytes,sizeof bytes) && q.open_tracks==7 && q.fifth[0] && !q.fifth[1]);
 p=q;
 for(int team=1;team<4;team++){p.choice.team=team;assert(sr_championship_start(&p,3,777));for(int r=0;r<7;r++)assert(sr_championship_result(&p,win));assert(sr_championship_collect_prize(&p));}assert(p.open_tracks==7);
 assert(sr_championship_start(&p,0,5));for(int i=0;i<4;i++)assert(sr_championship_result(&p,lose)==(i==3?3:1));assert(!sr_championship_collect_prize(&p));
 /* Old standalone scores survive rewriting the sidecar alongside the DOS tables. */
 p.legacy_record[0][2][1]=(sr_record){49000,170000,"MIL"};
 assert(sr_profile_encode(&p,bytes,sizeof bytes));
 assert(sr_profile_decode(&q,bytes,sizeof bytes));
 assert(!memcmp(p.legacy_record,q.legacy_record,sizeof p.legacy_record));
 /* Both extra scores survive new profiles. Version-one profiles retain
  * their records/progress and acquire zero scores for the new entrants. */
 saved=p;p.championship.points[4]=7;p.championship.points[5]=11;
 assert(sr_profile_encode(&p,bytes,sizeof bytes));assert(sr_profile_decode(&q,bytes,sizeof bytes));assert(!memcmp(&p,&q,sizeof p));
 unsigned char old[SR_PROFILE_LEGACY_BYTES];memcpy(old,bytes,sizeof old);old[8]=1;memset(old+2240,0,8);
 /* V1/V2 stored only music in the options word of both choice records. */
 old[32+8*4]=(unsigned char)p.choice.music;
 old[164+8*4]=(unsigned char)p.championship.choice.music;
 uint32_t legacy_crc=sr_crc32(0,old,sizeof old-4);for(int i=0;i<4;i++)old[sizeof old-4+i]=(unsigned char)(legacy_crc>>(i*8));
 sr_profile legacy=saved;legacy.championship.points[4]=legacy.championship.points[5]=0;
 /* V1/V2 had no custom setup slots on disk. The legacy loader provided the
  * automatic tyre in those slots; fresh DOS slots contain tyre zero. */
 for(int t=0;t<4;t++)for(int c=0;c<4;c++)for(int i=0;i<4;i++){
  assert(saved.setups[t][c][i].tyre==0);
  legacy.setups[t][c][i].tyre=-1;
 }
 legacy.choice.disable_damage=0;
 legacy.championship.choice.disable_damage=0;
 assert(sr_profile_decode(&q,old,sizeof old));assert(!memcmp(&q,&legacy,sizeof q));p=saved;
 old[8]=2;old[2240]=7;old[2244]=11;legacy_crc=sr_crc32(0,old,sizeof old-4);for(int i=0;i<4;i++)old[sizeof old-4+i]=(unsigned char)(legacy_crc>>(i*8));assert(sr_profile_decode(&q,old,sizeof old));assert(q.championship.points[4]==7 && q.championship.points[5]==11);
 /* A v4 profile has only the first name. Loading it preserves that slot,
  * even if unused bytes happen to contain a valid-looking second name. */
 memcpy(p.name,"ONE",4);
 memcpy(p.second_name,"TWO",4);
 assert(sr_profile_encode(&p,bytes,sizeof bytes));
 assert(sr_profile_decode(&q,bytes,sizeof bytes));
 assert(!strcmp(q.name,"ONE") && !strcmp(q.second_name,"TWO"));
 bytes[8]=4;
 legacy_crc=sr_crc32(0,bytes,SR_PROFILE_V6_BYTES-4);
 for(int i=0;i<4;i++)bytes[SR_PROFILE_V6_BYTES-4+i]=(unsigned char)(legacy_crc>>(8*i));
 assert(sr_profile_decode(&q,bytes,SR_PROFILE_V6_BYTES));
 assert(!strcmp(q.name,"ONE") && !strcmp(q.second_name,"MIL"));
 /* Independent custom slots survive process storage; Standard is immutable. */
 for(int team=0;team<4;team++)for(int car=0;car<5;car++)for(int slot=1;slot<=4;slot++){p.choice.team=team;p.choice.car=car;p.choice.setup.steering=(team+car+slot)%5;assert(sr_profile_setup_store(&p,slot));}
 assert(sr_profile_encode(&p,bytes,sizeof bytes));assert(sr_profile_decode(&q,bytes,sizeof bytes));assert(!memcmp(&p,&q,sizeof p));
 assert(sr_profile_setup_select(&p,0));assert(p.choice.setup.steering==2);assert(!sr_profile_setup_store(&p,0));
 for(int mode=1;mode<=2;mode++)for(int car=0;car<5;car++)for(int slot=0;slot<=4;slot++){
  sr_garage g={0,car,0,0};int action=sr_garage_event(&g,mode,1,SR_NAV_ENTER);
  if(car==4){assert(action==(mode==1?SR_GARAGE_RACE:SR_GARAGE_STAY));continue;}
  for(int i=0;i<slot;i++)sr_garage_event(&g,mode,1,SR_NAV_DOWN);
  assert(g.slot==slot);action=sr_garage_event(&g,mode,1,SR_NAV_ENTER);
  if(mode==1 && !slot){assert(action==SR_GARAGE_RACE);continue;}
  assert(g.stage==SR_GARAGE_ACTION);assert(sr_garage_event(&g,mode,1,SR_NAV_ENTER)==SR_GARAGE_RACE);
  for(int i=0;i<3;i++)sr_garage_event(&g,mode,1,SR_NAV_RIGHT);
  assert(sr_garage_event(&g,mode,1,SR_NAV_ENTER)==(slot?SR_GARAGE_CONFIGURE:SR_GARAGE_RACE));
  sr_garage_event(&g,mode,1,SR_NAV_ESCAPE);assert(g.stage==SR_GARAGE_SLOT);sr_garage_event(&g,mode,1,SR_NAV_ESCAPE);assert(sr_garage_event(&g,mode,1,SR_NAV_ESCAPE)==SR_GARAGE_BACK);
 }
 sr_name_entry name;sr_name_init(&name,"OLD");assert(name.selected==27);sr_name_event(&name,-1,'a');sr_name_event(&name,-1,'b');sr_name_event(&name,-1,'c');assert(!strcmp(name.name,"ABC") && name.selected==27);assert(sr_name_event(&name,SR_NAV_ENTER,0)==1);sr_name_event(&name,-1,8);assert(name.length==2 && name.selected==26);sr_name_event(&name,SR_NAV_ESCAPE,0);sr_name_event(&name,SR_NAV_RIGHT,0);assert(!sr_name_event(&name,SR_NAV_ENTER,0) && !name.quit);sr_name_event(&name,SR_NAV_ESCAPE,0);assert(name.answer==1 && !sr_name_event(&name,SR_NAV_ENTER,0) && !name.quit);sr_name_event(&name,SR_NAV_ESCAPE,0);sr_name_event(&name,SR_NAV_LEFT,0);assert(sr_name_event(&name,SR_NAV_ENTER,0)==2);

 /* Re-signed malformed wire data must fail safely, without partial output. */
 assert(sr_profile_encode(&p,bytes,sizeof bytes));unsigned char original[sizeof bytes];memcpy(original,bytes,sizeof bytes);
 unsigned seed=19;
 for(int trial=0;trial<3000;trial++){
  memcpy(bytes,original,sizeof bytes);seed=seed*1664525u+1013904223u;unsigned at=16+seed%(sizeof bytes-20);bytes[at]^=(unsigned char)(seed>>24|1);uint32_t crc=sr_crc32(0,bytes,sizeof bytes-4);for(int k=0;k<4;k++)bytes[sizeof bytes-4+k]=(unsigned char)(crc>>(8*k));saved=q;
  if(!sr_profile_decode(&q,bytes,sizeof bytes))assert(!memcmp(&q,&saved,sizeof q));else assert(sr_profile_valid(&q));
 }
 unsigned char frame[24],header[80];sr_replay_frame f={{.7f,.2f,1,0},-.3f,1,0,123},g;assert(sr_replay_frame_encode(&f,frame,sizeof frame));assert(sr_replay_frame_decode(&g,frame,sizeof frame));assert(!memcmp(&f,&g,sizeof f));frame[2]^=4;assert(!sr_replay_frame_decode(&g,frame,sizeof frame));sr_replay_info h={p.choice,400,0,0,1,SR_PRIVATE_REPLAY_VERSION,1},j;assert(sr_replay_header_encode(&h,header,80));assert(sr_replay_header_decode(&j,header,80) && j.version==SR_PRIVATE_REPLAY_VERSION && j.fifth==1 && j.start_side==1);header[5]^=1;assert(!sr_replay_header_decode(&j,header,80));return 0;}
