#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_sim_random.h"
#include <math.h>
#include <string.h>
/* Italian STARTL tables at 0x112dcc / 0x112f64; data, not S2 assumptions. */
const int rally_league[4][7]={{4,1,0,1,2,1,3},{5,2,0,2,1,1,2},{6,3,0,3,0,1,2},{7,4,1,0,0,0,2}};
const int rally_track_order[7]={2,3,4,5,1,0,6};
static void put(unsigned char*p,uint32_t x){for(int i=0;i<4;i++)p[i]=(unsigned char)(x>>(i*8));}
static uint32_t get(const unsigned char*p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
uint32_t rally_crc32(uint32_t crc,const void *data,size_t size){const unsigned char*p=data;crc=~crc;for(size_t i=0;i<size;i++){crc^=p[i];for(int b=0;b<8;b++)crc=crc>>1^(0xedb88320u&-(crc&1));}return ~crc;}
int rally_lap_slot(int laps){return laps==1?0:laps==3?1:laps==5?2:laps==10?3:-1;}
int rally_choice_valid(const rally_choice*c){return c && (unsigned)c->detail<=2 && (unsigned)c->disable_damage<=1 && (unsigned)c->hide_ghost<=1 && c->mode>=0 && c->mode<=RALLY_FREE_DRIVING && c->track>=1 && c->track<=7 && c->car>=0 && c->car<5 && c->team>=0 && c->team<4 && c->condition>=0 && c->condition<3 && rally_lap_slot(c->laps)>=0 && c->difficulty>=0 && c->difficulty<3 && c->automatic>=0 && c->automatic<2 && c->music>=0 && c->music<2 && c->setup.steering>=0 && c->setup.steering<=4 && c->setup.gearing>=0 && c->setup.gearing<=4 && c->setup.tyre>=-1 && c->setup.tyre<=2 && c->setup.front_spring>=0 && c->setup.front_spring<=4 && c->setup.rear_spring>=0 && c->setup.rear_spring<=4 && c->setup.brake_balance>=0 && c->setup.brake_balance<=4;}
static const rally_car_setup standard_setup={2,2,-1,2,2,2};
static int setup_valid(const rally_car_setup *s){return s->steering>=0 && s->steering<=4 && s->gearing>=0 && s->gearing<=4 && s->tyre>=-1 && s->tyre<=2 && s->front_spring>=0 && s->front_spring<=4 && s->rear_spring>=0 && s->rear_spring<=4 && s->brake_balance>=0 && s->brake_balance<=4;}
static void setup_init(rally_profile*p){for(int t=0;t<4;t++)for(int c=0;c<5;c++)for(int i=0;i<4;i++)p->setups[t][c][i]=standard_setup;}
int rally_profile_setup_select(rally_profile*p,int slot){if(!p || slot<0 || slot>4 || !rally_choice_valid(&p->choice))return 0;int t=p->choice.team,c=p->choice.car;p->choice.setup=slot?p->setups[t][c][slot-1]:standard_setup;p->selected_setup[t][c]=slot;return 1;}
int rally_profile_setup_store(rally_profile*p,int slot){if(!p || slot<1 || slot>4 || !rally_choice_valid(&p->choice))return 0;p->setups[p->choice.team][p->choice.car][slot-1]=p->choice.setup;p->selected_setup[p->choice.team][p->choice.car]=slot;return 1;}
/* 0x31ff4 navigation: car -> Standard/four custom slots -> mode actions. */
int rally_garage_input(rally_garage *g,int mode,int fifth,int event,rally_menu_cue *cue)
{
 *cue=(rally_menu_cue){.sample=-1};
 if(!g || mode<RALLY_CHAMPIONSHIP || mode>RALLY_TIME_ATTACK || (unsigned)fifth>1 ||
    (unsigned)g->stage>2 || (unsigned)g->car>=4u+fifth || (unsigned)g->slot>4 ||
    (unsigned)g->action>2 || (unsigned)event>RALLY_NAV_ESCAPE)return RALLY_GARAGE_STAY;
 if(event==RALLY_NAV_ESCAPE){
  if(!g->stage)return RALLY_GARAGE_BACK;
  g->stage=g->car==4?0:g->stage-1;
  return RALLY_GARAGE_STAY;
 }
 if(event==RALLY_NAV_ENTER)*cue=(rally_menu_cue){6,0,g->car<4};
 int horizontal=(event==RALLY_NAV_RIGHT)-(event==RALLY_NAV_LEFT);
 int vertical=(event==RALLY_NAV_DOWN)-(event==RALLY_NAV_UP);
 if(g->stage==RALLY_GARAGE_CAR){
  if(horizontal){
   g->car=(g->car+horizontal+4+fifth)%(4+fifth);
   cue->sample=11;
  }else if(event==RALLY_NAV_ENTER){
   if(g->car==4 && mode==RALLY_CHAMPIONSHIP)return RALLY_GARAGE_RACE;
   g->stage=g->car==4?RALLY_GARAGE_ACTION:RALLY_GARAGE_SLOT;
  }
 }else if(g->stage==RALLY_GARAGE_SLOT){
  if(vertical && (unsigned)(g->slot+vertical)<5){g->slot+=vertical;cue->sample=8;}
  if(event==RALLY_NAV_ENTER){
   if(mode==RALLY_CHAMPIONSHIP && !g->slot)return RALLY_GARAGE_RACE;
   g->stage=RALLY_GARAGE_ACTION;
  }
 }else{
  int last=mode==RALLY_TIME_ATTACK && g->slot && g->car<4?2:1;
  if(horizontal && g->action+horizontal>=0 && g->action+horizontal<=last){
   g->action+=horizontal;
   cue->sample=8;
  }
  if(event==RALLY_NAV_ENTER)
   return g->car<4 && g->slot && g->action==last?RALLY_GARAGE_CONFIGURE:RALLY_GARAGE_RACE;
 }
 return RALLY_GARAGE_STAY;
}
int rally_garage_event(rally_garage *g,int mode,int fifth,int event)
{
 rally_menu_cue cue;
 return rally_garage_input(g,mode,fifth,event,&cue);
}
void rally_setup_editor_init(rally_setup_editor*e,const rally_car_setup*s){if(e && s){memset(e,0,sizeof *e);e->draft=*s;}}
/* STARTL 0x33bcd advances the component panel after handling the event. */
void rally_setup_editor_tick(rally_setup_editor *editor,float step)
{
 float phase=(float)(editor->phase+(editor->editing?8.:-8.)*step);
 editor->phase=phase<0?0:phase>1?1:phase;
}
/* STARTL 0x33b67..0x33ebd. Direct calls use framebuffer coordinates.
 * The centering service takes its y in 320x200 logical units in every build. */
void rally_setup_editor_draw(rally_setup_editor *e,int scale,unsigned ticks,float step,rally_setup_draw_fn draw)
{
 static const int cursor[8][3]={{250,34,101},{277,34,101},{250,66,101},{277,66,101},
                                 {250,98,101},{277,98,101},{250,130,102},{250,157,102}};
 int row=e->selected,tyres=row==2,value=e->candidate;
 const int *mark=cursor[row];
 draw(RALLY_SETUP_SPRITE,99,250*scale,34*scale);
 draw(RALLY_SETUP_SPRITE,100,250*scale,132*scale);
 draw(RALLY_SETUP_CENTRE,9,0,2);
 draw(RALLY_SETUP_SPRITE,mark[2],mark[0]*scale,mark[1]*scale);
 rally_setup_editor_tick(e,step);
 int x=(int)((e->phase*(tyres?107.:87.)-45.)*scale);
 draw(RALLY_SETUP_SPRITE,111+(row<6?row:5),x,(tyres?85:90)*scale);
 int blink=((ticks-e->blink_origin)&63)<32;
 if(tyres){
  int y=(int)((200.-55.*e->phase)*scale);
  for(int i=0;i<3;i++)draw(RALLY_SETUP_SPRITE,117+i,(8+52*i)*scale,y);
  draw(RALLY_SETUP_TEXT,86+value,170*scale,(int)((200.-47.*e->phase)*scale));
  if(blink)draw(RALLY_SETUP_SPRITE,120,(8+52*value)*scale,y);
 }else{
  float offset=e->phase*50.f;
  int y=(int)((200.-offset)*scale);
  draw(RALLY_SETUP_SPRITE,103,17*scale,y);
  draw(RALLY_SETUP_SPRITE,e->left?110:122,5*scale,(int)((210.-offset)*scale));
  draw(RALLY_SETUP_SPRITE,e->right?109:121,104*scale,(int)((206.-50.*e->phase)*scale));
  if(blink)draw(RALLY_SETUP_SPRITE,104+value,(17+16*value)*scale,(int)((200.-50.*e->phase)*scale));
 }
 e->left=fmaxf(0,(float)(e->left-15.*step));
 e->right=fmaxf(0,(float)(e->right-15.*step));
 draw(RALLY_SETUP_CENTRE,15+row,0,178);
}
int rally_setup_editor_event(rally_setup_editor *e,int event)
{
 if(!e)return 0;
 e->cue=(rally_menu_cue){.sample=-1};
 if((unsigned)e->selected>7 || (unsigned)e->editing>1 || !setup_valid(&e->draft))return 0;
 if(e->editing && (e->selected>=6 || e->candidate< -1 || e->candidate>(e->selected==2?2:4)))return 0;
 int *values[]={&e->draft.steering,&e->draft.brake_balance,&e->draft.tyre,&e->draft.gearing,
                &e->draft.front_spring,&e->draft.rear_spring};
 if(event>=RALLY_NAV_LEFT && event<=RALLY_NAV_DOWN && e->phase!=0 && e->phase!=1)return 0;
 if(e->editing){
  if(event==RALLY_NAV_ESCAPE || event==RALLY_NAV_ENTER){
   if(event==RALLY_NAV_ENTER)*values[e->selected]=e->candidate;
   e->editing=0;e->cue=(rally_menu_cue){4,0,1};
  }else if(event==RALLY_NAV_LEFT){
   e->left=1;e->cue.sample=0;
   if(e->candidate>0)e->candidate--;
  }else if(event==RALLY_NAV_RIGHT){
   e->right=1;
   if(e->candidate<(e->selected==2?2:4)){e->candidate++;e->cue.sample=0;}
  }
  return 0;
 }
 switch(event){
 case RALLY_NAV_UP:
  if(e->selected>=6)e->selected--;else if(e->selected>1)e->selected-=2;
  break;
 case RALLY_NAV_DOWN:
  if(e->selected<5)e->selected+=2;else if(e->selected<7)e->selected++;
  break;
 case RALLY_NAV_LEFT:
  if(e->selected){e->selected--;e->cue.sample=12;}
  break;
 case RALLY_NAV_RIGHT:
  if(e->selected<7){e->selected++;e->cue.sample=12;}
  break;
 case RALLY_NAV_ESCAPE:e->selected=7;break;
 case RALLY_NAV_ENTER:
  if(e->selected>=6){
   e->cue.sample=e->selected==6?7:13;
   return e->selected==6?1:2;
  }
  e->cue=(rally_menu_cue){4,13000,1};
  e->editing=1;e->phase=0;e->candidate=*values[e->selected];
  break;
 }
 return 0;
}
void rally_name_init(rally_name_entry*n,const char*s){if(!n)return;*n=(rally_name_entry){.selected=27};for(int i=0;i<3;i++)n->name[i]=s && *s?*s++:'A';}
int rally_name_input(rally_name_entry *n,int event,int character,rally_menu_cue *cue)
{
    *cue=(rally_menu_cue){.sample=-1};
    if(!n || n->selected<0 || n->selected>27 || n->length<0 || n->length>3)return 0;
    if(n->quit){
        if(event==RALLY_NAV_LEFT)n->answer=0;
        if(event==RALLY_NAV_RIGHT)n->answer=1;
        if(event==RALLY_NAV_ESCAPE)n->quit=0;
        if(event==RALLY_NAV_ENTER){if(!n->answer)return 2;n->quit=0;}
        return 0;
    }
    if(event==RALLY_NAV_ESCAPE){n->quit=1;return 0;}
    if(character>='a' && character<='z')character-=32;
    if(character>='A' && character<='Z'){
        if(n->length<3){
            n->name[n->length++]=(char)character;
            n->selected=n->length==3?27:character-'A';
            cue->sample=0;
        }
        return 0;
    }
    if(character==8 || (event==RALLY_NAV_ENTER && n->selected==26)){
        if(n->length)n->length--;
        n->selected=26;
        return 0;
    }
    if(event==RALLY_NAV_ENTER){
        if(n->selected==27){cue->sample=1;return 1;}
        if(n->length<3){
            n->name[n->length++]=(char)('A'+n->selected);
            if(n->length==3)n->selected=27;
            cue->sample=0;
        }
        return 0;
    }
    int previous=n->selected;
    if(event==RALLY_NAV_LEFT && previous>0)n->selected--;
    if(event==RALLY_NAV_RIGHT && previous<27)n->selected++;
    if(event==RALLY_NAV_UP && previous>6)n->selected-=7;
    if(event==RALLY_NAV_DOWN && previous<21)n->selected+=7;
    if(n->selected!=previous)cue->sample=8;
    return 0;
}
int rally_name_event(rally_name_entry *n,int event,int character)
{
    rally_menu_cue cue;
    return rally_name_input(n,event,character,&cue);
}
static int name_valid(const char*s){int n=0;for(;n<16 && s[n];n++)if((unsigned char)s[n]<32 || (unsigned char)s[n]>126)return 0;return n>0 && n<16;}
void rally_profile_init(rally_profile *p)
{
 memset(p,0,sizeof *p);
 rally_choice_disk_init(&p->scores);
 strcpy(p->name,"MIL");
 strcpy(p->second_name,"MIL");
 /* Fresh DOS choices, in the native difficulty and damage conventions. */
 p->choice=(rally_choice){.mode=RALLY_ARCADE,.track=3,.laps=3,.difficulty=1,
                          .automatic=1,.music=1,.setup={2,2,-1,2,2,2},
                          .detail=2,.disable_damage=1};
 p->open_tracks=3;
 p->championship.choice=p->choice;
 p->championship.seed=1;
 setup_init(p);
 /* The standard (automatic tyre) slot is separate from the 16 DOS custom
  * slots per team. 0x2a51c stores tyre zero in every fresh custom slot. */
 for(int t=0;t<4;t++)for(int c=0;c<4;c++)for(int i=0;i<4;i++)p->setups[t][c][i].tyre=0;
}
/* Read the original CONFIG/CHOICE.DAT into the standalone profile on first use.
 * Keep the entire DOS block, including unused words and replay associations. */
int rally_profile_from_dos(rally_profile *out,const unsigned char *file,size_t size)
{
 if(!out || !file || size!=RALLY_CHOICE_DISK_BYTES)return 0;
 rally_profile p;
 rally_profile_init(&p);
 rally_choice_disk_decode(&p.scores,file);
 const unsigned char *d=p.scores.data;
 if(d[7] || d[11])return 0;
 memcpy(p.name,d+4,4);
 memcpy(p.second_name,d+8,4);
 /* 0x36994, 0x37528 and 0x2af24 use these menu words directly. */
 unsigned team=get(d),circuit=get(d+0x1c),tracks=get(d+0x24),league=get(d+0x28);
 if(team>=4 || circuit>=7 || tracks>4 || league>3)return 0;
 p.choice.team=team;
 p.circuit_slot=circuit;
 p.choice.track=rally_track_order[circuit]+1;
 p.open_tracks=3+tracks;
 p.open_league=league;
 for(int player=0;player<2;player++){
  p.manual[player]=(int)get(d+12+4*player);
  p.battle_car[player]=(int)get(d+20+4*player);
 }
 static const unsigned limits[8]={2,3,4,3,2,2,2,2};
 unsigned pref[8];
 for(int i=0;i<8;i++){
  pref[i]=get(d+0x38+4*i);
  if(pref[i]>=limits[i])return 0;
 }
 static const int laps[4]={1,3,5,10};
 p.choice.automatic=!pref[0];p.choice.detail=pref[1];p.choice.laps=laps[pref[2]];
 p.choice.difficulty=2-pref[3];p.battle_opponents=pref[4];p.choice.hide_ghost=pref[5];
 p.choice.disable_damage=!pref[6];p.choice.music=!pref[7];
 for(int t=0;t<4;t++){
  const unsigned char *garage=d+0xc4+0x188*t;
  if(t==(int)team)p.choice.car=(int)get(garage);
  p.fifth[t]=(int)get(garage+4);
  for(int car=0;car<4;car++)for(int slot=0;slot<4;slot++){
   const unsigned char *v=garage+8+(car*4+slot)*24;
   p.setups[t][car][slot]=(rally_car_setup){(int)get(v),(int)get(v+4),(int)get(v+8),
                                            (int)get(v+12),(int)get(v+16),(int)get(v+20)};
  }
 }
 if(!rally_profile_valid(&p))return 0;
 *out=p;
 return 1;
}

static int rally_championship_won(const rally_championship *championship)
{
 for(int i=1;i<6;i++)
  if(championship->points[i]>championship->points[0])return 0;
 return 1;
}

int rally_profile_valid(const rally_profile*p){if(!p || p->second_name[3] || strspn(p->second_name,"ABCDEFGHIJKLMNOPQRSTUVWXYZ")!=3 || !name_valid(p->name) || !rally_choice_valid(&p->choice) || p->choice.mode>RALLY_TIME_ATTACK || p->open_league<0 || p->open_league>3 || p->open_tracks<3 || p->open_tracks>7)return 0;
 for(int i=0;i<2;i++)if((unsigned)p->manual[i]>1 || (unsigned)p->battle_car[i]>4)return 0;
 if((unsigned)p->circuit_slot>=7 || (unsigned)p->battle_opponents>1)return 0;
 for(int t=0;t<4;t++)for(int c=0;c<5;c++){if(p->selected_setup[t][c]<0 || p->selected_setup[t][c]>4)return 0;for(int i=0;i<4;i++)if(!setup_valid(&p->setups[t][c][i]))return 0;}
 const rally_championship*c=&p->championship;
 if(c->active<0 || c->active>1 || c->league<0 || c->league>3 || c->round<0 || c->round>rally_league[c->league][0] || c->weather_left<0 || c->weather_left>4 || c->condition<0 || c->condition>2 || !c->seed || c->team<0 || c->team>3 || c->car<0 || c->car>4 || !rally_choice_valid(&c->choice) || c->choice.mode>RALLY_TIME_ATTACK || (c->active && c->round>=rally_league[c->league][0]))return 0;
 if((unsigned)c->prize_pending>1 || (c->prize_pending && (c->active || c->round!=rally_league[c->league][0] || !rally_championship_won(c))))return 0;
 for(int i=0;i<4;i++)if(p->fifth[i]<0 || p->fifth[i]>1)return 0;
 for(int i=0;i<6;i++)if(c->points[i]<0 || c->points[i]>70)return 0;
 for(int m=0;m<3;m++)for(int t=0;t<7;t++)for(int l=0;l<4;l++){const rally_record*r=&p->legacy_record[m][t][l];if(r->lap>36000000 || r->total>36000000 || ((r->lap || r->total) && !name_valid(r->name)))return 0;}
 return 1;}
/* Profile v4 and replay v6 retain the 60-byte choice record. Its former
 * music word now also records race settings required for deterministic replay.
 * In older versions only bit zero is valid. Their detail default was high. */
static void choice_put(unsigned char *p,const rally_choice *c)
{
 unsigned settings=c->music | ((2-c->detail)<<1) | (c->disable_damage<<3) | (c->hide_ghost<<4);
 int fields[15]={c->mode,c->track,c->car,c->team,c->condition,c->laps,c->difficulty,c->automatic,
                 (int)settings,c->setup.steering,c->setup.gearing,c->setup.tyre+1,
                 c->setup.front_spring,c->setup.rear_spring,c->setup.brake_balance};
 for(int i=0;i<15;i++)put(p+4*i,(uint32_t)fields[i]);
}
static int choice_get(rally_choice *c,const unsigned char *p,int extended)
{
 int a[15];
 for(int i=0;i<15;i++){
  uint32_t field=get(p+4*i);
  if(field>1000)return 0;
  a[i]=(int)field;
 }
 unsigned settings=(unsigned)a[8];
 if(settings>(extended?31u:1u))return 0;
 *c=(rally_choice){a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7],settings&1,
                   {a[9],a[10],a[11]-1,a[12],a[13],a[14]},
                   2-(int)((settings>>1)&3),(settings>>3)&1,(settings>>4)&1};
 return rally_choice_valid(c);
}
void rally_profile_sync_dos(rally_profile *p)
{
 unsigned char *d=p->scores.data;
 const rally_choice *c=&p->choice;
 put(d,c->team);
 /* DOS names occupy four bytes; old standalone profiles can have longer names. */
 size_t name_length=strlen(p->name);
 if(name_length>3)name_length=3;
 memcpy(d+4,p->name,name_length);
 d[4+name_length]=0;
 memcpy(d+8,p->second_name,4);
 for(int player=0;player<2;player++){
  put(d+12+4*player,p->manual[player]);
  put(d+20+4*player,p->battle_car[player]);
 }
 put(d+0x1c,p->circuit_slot);
 put(d+0x24,p->open_tracks-3);
 put(d+0x28,p->open_league);
 const unsigned pref[]={!c->automatic,c->detail,rally_lap_slot(c->laps),2-c->difficulty,
                        p->battle_opponents,c->hide_ghost,!c->disable_damage,!c->music};
 for(int i=0;i<8;i++)put(d+0x38+4*i,pref[i]);
 for(int t=0;t<4;t++){
  unsigned char *garage=d+0xc4+0x188*t;
  if(t==c->team)put(garage,c->car);
  put(garage+4,p->fifth[t]);
  for(int car=0;car<4;car++)for(int slot=0;slot<4;slot++){
   unsigned char *v=garage+8+(car*4+slot)*24;
   const rally_car_setup *set=&p->setups[t][car][slot];
   const int words[]={set->steering,set->gearing,set->tyre,set->front_spring,set->rear_spring,set->brake_balance};
   for(int i=0;i<6;i++)put(v+4*i,(uint32_t)words[i]);
  }
 }
}

int rally_profile_encode(const rally_profile*s,unsigned char*out,size_t size){if(!out || size!=RALLY_PROFILE_BYTES || !rally_profile_valid(s))return 0;unsigned char p[RALLY_PROFILE_BYTES]={0};memcpy(p,"OSRALLY4",8);put(p+8,7);memcpy(p+2248,s->second_name,4);memcpy(p+16,s->name,16);choice_put(p+32,&s->choice);put(p+92,s->open_league);put(p+96,s->open_tracks);for(int i=0;i<4;i++)put(p+100+4*i,s->fifth[i]);
 for(int i=0;i<2;i++){put(p+2252+4*i,s->manual[i]);put(p+2260+4*i,s->battle_car[i]);}
 put(p+2268,s->circuit_slot);put(p+2272,s->battle_opponents);put(p+2276,s->championship.prize_pending);
 const rally_championship*c=&s->championship;int a[7]={c->active,c->league,c->round,c->team,c->car,c->weather_left,c->condition};for(int i=0;i<7;i++)put(p+116+4*i,a[i]);put(p+144,c->seed);for(int i=0;i<4;i++)put(p+148+4*i,c->points[i]);choice_put(p+164,&c->choice);for(int i=4;i<6;i++)put(p+2240+4*(i-4),c->points[i]);
 int at=2304;for(int t=0;t<4;t++)for(int c=0;c<5;c++)for(int i=0;i<4;i++){const rally_car_setup*v=&s->setups[t][c][i];int fields[6]={v->steering,v->gearing,v->tyre+1,v->front_spring,v->rear_spring,v->brake_balance};for(int k=0;k<6;k++){put(p+at,fields[k]);at+=4;}}
 for(int t=0;t<4;t++)for(int c=0;c<5;c++){put(p+at,s->selected_setup[t][c]);at+=4;}
 at=224;for(int m=0;m<3;m++)for(int t=0;t<7;t++)for(int l=0;l<4;l++){const rally_record*r=&s->legacy_record[m][t][l];put(p+at,r->lap);put(p+at+4,r->total);memcpy(p+at+8,r->name,16);at+=24;}rally_choice_disk_encode(&s->scores,p+RALLY_PROFILE_V6_BYTES-4);put(p+size-4,rally_crc32(0,p,size-4));memcpy(out,p,size);return 1;}
int rally_profile_decode(rally_profile*out,const unsigned char*p,size_t size){
 if(!out || !p || size<16 || memcmp(p,"OSRALLY4",8))return 0;
 unsigned version=get(p+8);
 if(version<1 || version>7)return 0;
 size_t expected=version<3?RALLY_PROFILE_LEGACY_BYTES:version<7?RALLY_PROFILE_V6_BYTES:RALLY_PROFILE_BYTES;
 if(size!=expected || get(p+size-4)!=rally_crc32(0,p,size-4))return 0;
 rally_profile s={0};
 if(version==7)rally_choice_disk_decode(&s.scores,p+RALLY_PROFILE_V6_BYTES-4);
 else rally_choice_disk_init(&s.scores);
 memcpy(s.second_name,get(p+8)>=5?(const char*)p+2248:"MIL",4);memcpy(s.name,p+16,16);if(!choice_get(&s.choice,p+32,get(p+8)>=4))return 0;s.open_league=get(p+92);s.open_tracks=get(p+96);for(int i=0;i<4;i++)s.fifth[i]=get(p+100+i*4);
 if(get(p+8)>=6){
  for(int i=0;i<2;i++){s.manual[i]=get(p+2252+4*i);s.battle_car[i]=get(p+2260+4*i);}
  s.circuit_slot=get(p+2268);s.battle_opponents=get(p+2272);
  if(version>=7)s.championship.prize_pending=get(p+2276);
 }else{
  s.manual[0]=!s.choice.automatic;
  for(int i=0;i<s.open_tracks && i<7;i++)if(rally_track_order[i]+1==s.choice.track)s.circuit_slot=i;
 }
 rally_championship*c=&s.championship;int*a[]={&c->active,&c->league,&c->round,&c->team,&c->car,&c->weather_left,&c->condition};for(int i=0;i<7;i++)*a[i]=get(p+116+4*i);c->seed=get(p+144);for(int i=0;i<4;i++)c->points[i]=get(p+148+4*i);if(!choice_get(&c->choice,p+164,get(p+8)>=4))return 0;if(get(p+8)>=2)for(int i=4;i<6;i++)c->points[i]=get(p+2240+4*(i-4));
 setup_init(&s);int at=2304;
 if(get(p+8)>=3){for(int t=0;t<4;t++)for(int c=0;c<5;c++)for(int i=0;i<4;i++){int v[6];for(int k=0;k<6;k++){uint32_t x=get(p+at);if(x>5)return 0;v[k]=(int)x;at+=4;}s.setups[t][c][i]=(rally_car_setup){v[0],v[1],v[2]-1,v[3],v[4],v[5]};}for(int t=0;t<4;t++)for(int c=0;c<5;c++){uint32_t x=get(p+at);if(x>4)return 0;s.selected_setup[t][c]=x;at+=4;}}
 else if(memcmp(&s.choice.setup,&standard_setup,sizeof standard_setup)){s.setups[s.choice.team][s.choice.car][0]=s.choice.setup;s.selected_setup[s.choice.team][s.choice.car]=1;}
 at=224;for(int m=0;m<3;m++)for(int t=0;t<7;t++)for(int l=0;l<4;l++){rally_record*r=&s.legacy_record[m][t][l];r->lap=get(p+at);r->total=get(p+at+4);memcpy(r->name,p+at+8,16);at+=24;}
 if(!rally_profile_valid(&s))return 0;
 /* Older standalone saves granted the team car before the seventh track.
  * A completed winning fourth league and that team's already awarded car
  * identify the affected save without changing imported DOS choices. */
 if(!c->prize_pending && !c->active && c->league==3 && c->round==rally_league[3][0] &&
    s.open_tracks==6 && s.fifth[c->team] && rally_championship_won(c))s.open_tracks=7;
 *out=s;return 1;}
int rally_championship_start(rally_profile *p,int league,uint32_t seed)
{
 if(!rally_profile_valid(p) || league<0 || league>p->open_league ||
    (p->choice.car==4 && !p->fifth[p->choice.team]) || !seed)return 0;
 p->championship=(rally_championship){
  .active=1,.league=league,.team=p->choice.team,.car=p->choice.car,
  .weather_left=league,.seed=seed,.choice=p->choice
 };
 p->championship.choice.mode=RALLY_CHAMPIONSHIP;
 return 1;
}
int rally_championship_weather(const rally_championship *c,uint32_t *state)
{
 static const int weather[7]={-1,-1,-1,-2,-1,-1,-2};
 *state=(c->round+1)*c->seed;
 if(!c->weather_left)return 0;
 int draw=rally_random_next(state)&63;
 int available=rally_league[c->league][0]-c->round-rally_league[c->league][5];
 if((draw>=32 && available>c->weather_left) || weather[c->round]==-2)return 0;
 return weather[c->round]==0 ? 1 : weather[c->round]==1 ? 2 : (int)(rally_random_next(state)&1)+1;
}
int rally_championship_next(rally_profile*p,rally_choice*out)
{
 if(!rally_profile_valid(p) || !out || !p->championship.active)return 0;
 rally_championship*c=&p->championship;
 if(c->round>=rally_league[c->league][0])return 0;
 rally_choice choice=c->choice;
 choice.mode=RALLY_CHAMPIONSHIP;choice.track=rally_track_order[c->round]+1;
 choice.team=c->team;choice.car=c->car;choice.laps=p->choice.laps;choice.difficulty=rally_league[c->league][4];
 /* A menu preview does not advance the running program's random state. */
 uint32_t preview;
 choice.condition=rally_championship_weather(c,&preview);
 *out=choice;
 return 1;
}
int rally_championship_result(rally_profile *profile,const int places[6])
{
 if(!rally_profile_valid(profile) || !profile->championship.active || !places)return 0;
 unsigned mask=0;
 for(int i=0;i<6;i++){
  if(places[i]<1 || places[i]>6 || (mask&(1u<<places[i])))return 0;
  mask|=1u<<places[i];
 }
 rally_choice choice;
 if(!rally_championship_next(profile,&choice))return 0;
 rally_championship *championship=&profile->championship;
 if(choice.condition && championship->weather_left)championship->weather_left--;
 static const int points[6]={10,6,3,1,0,0};
 for(int i=0;i<6;i++)championship->points[i]+=points[places[i]-1];
 championship->round++;
 if(championship->round<rally_league[championship->league][0])return 1;
 championship->active=0;
 championship->prize_pending=rally_championship_won(championship);
 return championship->prize_pending?2:3;
}

int rally_championship_collect_prize(rally_profile *profile)
{
 if(!rally_profile_valid(profile))return 0;
 const rally_championship *championship=&profile->championship;
 const int *award=rally_league[championship->league];
 if(championship->active || championship->round!=award[0] || !rally_championship_won(championship))return 0;
 /* STARTL 0x3910e, after confirming the final standings. CHOICE.DAT
  * counts unlocked tracks beyond the three available at the start. */
 if(award[2])profile->fifth[championship->team]=1;
 if(profile->open_league<award[3])profile->open_league=award[3];
 if(award[1]){
  int unlocked=3+award[1];
  if(profile->open_tracks<unlocked)profile->open_tracks=unlocked;
 }else if(profile->fifth[0] && profile->fifth[1] && profile->fifth[2] && profile->fifth[3]){
  profile->open_tracks=7;
 }
 profile->championship.prize_pending=0;
 return 1;
}

int rally_championship_abandon(rally_profile *profile,const int places[6])
{
 if(!places)return 0;
 int standings[6];
 memcpy(standings,places,sizeof standings);
 /* For a non-finisher, the post-race standings exchange the player and
  * last-place entrant before awarding the round's points. */
 for(int car=1;car<6;car++)
  if(standings[car]==6){
   standings[car]=standings[0];
   standings[0]=6;
   break;
  }
 return rally_championship_result(profile,standings);
}
int rally_replay_header_encode(const rally_replay_info *r,unsigned char *p,size_t n)
{
 if(!r || !p || n!=80 || !rally_choice_valid(&r->choice) || r->frames<1 ||
    r->frames>100000 || (unsigned)r->start_side>1 || (unsigned)r->fifth>1)return 0;
 memset(p,0,n);
 memcpy(p,"OSRRPL4",7);
 p[7]=(unsigned char)(r->start_side | r->fifth<<1);
 put(p+8,RALLY_PRIVATE_REPLAY_VERSION);
 choice_put(p+12,&r->choice);
 put(p+72,r->frames);
 put(p+76,rally_crc32(0,p,76));
 return 1;
}

int rally_replay_header_decode(rally_replay_info *r,const unsigned char *p,size_t n)
{
 if(!r || !p || n!=80 || memcmp(p,"OSRRPL4",7) || get(p+76)!=rally_crc32(0,p,76))return 0;
 rally_replay_info out={0};
 out.version=get(p+8);
 if(out.version<5 || out.version>RALLY_PRIVATE_REPLAY_VERSION || p[7]>(out.version>=9?3:1))return 0;
 out.start_side=p[7]&1;
 out.fifth=(p[7]>>1)&1;
 if(!choice_get(&out.choice,p+12,out.version>=6))return 0;
 out.frames=get(p+72);
 if(!rally_choice_valid(&out.choice) || out.frames<1 || out.frames>100000)return 0;
 *r=out;
 return 1;
}
static int frame_valid(const rally_replay_frame*f){return f && isfinite(f->pedals.accelerator) && f->pedals.accelerator>=0 && f->pedals.accelerator<=1 && isfinite(f->pedals.brake) && f->pedals.brake>=0 && f->pedals.brake<=1 && isfinite(f->steer) && fabsf(f->steer)<=1 && (unsigned)f->pedals.gear_up<=1 && (unsigned)f->pedals.gear_down<=1 && (unsigned)f->analog<=1 && (unsigned)f->pilot<=1;}
int rally_replay_frame_encode(const rally_replay_frame*f,unsigned char*p,size_t n){if(!p || n!=24 || !frame_valid(f))return 0;float v[3]={f->pedals.accelerator,f->pedals.brake,f->steer};for(int i=0;i<3;i++){uint32_t bits;memcpy(&bits,v+i,4);put(p+i*4,bits);}put(p+12,f->pedals.gear_up|f->pedals.gear_down<<1|f->analog<<2|f->pilot<<3);put(p+16,f->ticks);put(p+20,rally_crc32(0,p,20));return 1;}
int rally_replay_frame_decode(rally_replay_frame*out,const unsigned char*p,size_t n){if(!out || !p || n!=24 || get(p+20)!=rally_crc32(0,p,20) || get(p+12)>15)return 0;rally_replay_frame f={0};float v[3];for(int i=0;i<3;i++){uint32_t bits=get(p+i*4);memcpy(v+i,&bits,4);}f.pedals.accelerator=v[0];f.pedals.brake=v[1];f.steer=v[2];unsigned flags=get(p+12);f.pedals.gear_up=flags&1;f.pedals.gear_down=flags>>1&1;f.analog=flags>>2&1;f.pilot=flags>>3&1;f.ticks=get(p+16);if(!frame_valid(&f))return 0;*out=f;return 1;}
