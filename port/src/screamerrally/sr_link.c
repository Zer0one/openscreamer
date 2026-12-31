/*
 * sr_link.c - Rally's network game (sr_link.h).  The rules, the times and the numbers are
 * STARTL's: 0x2e99c the list, 0x2f2cc the exchange of a page, 0x295f0 that of a race's frame.
 *
 * ITS FAULTS ARE CORRECTED WHERE `fixes` IS SET (host/settings.h, network_fixes: the choice of
 * whoever starts the game goes with the start, and all follow it), and are as they were where not:
 *   a game started again after the leader went back to the list counts its exchanges from nought
 *     on every machine: the original goes on counting, and a player who came in meanwhile can
 *     never meet the others;
 *   whoever starts says which players start, so that nobody waits for one the others have not seen;
 *   when several have left a race of a championship all of them are taken out of it: the original
 *     looks at one too few, and waits for ever for the last;
 *   the places of such a race are taken once for all (sr_link_league_places);
 *   whoever takes the place of one who is gone has a slot of his own on the next grid.
 * ONE THING IS SO IN EITHER CASE, being the line's and not the game's: when the host's session is
 * over the others are gone at once.  IPX has no such end; here no packet can come any more.
 */
#include <string.h>

#include "common/maths.h"
#include "host/clock.h"
#include "host/link.h"
#include "host/message.h"
#include "host/settings.h"
#include "screamerrally/sr_link.h"
#include "screamerrally/sr_sim_drive.h"

static uint32_t ticks_now(void){return (uint32_t)(host_ms()/10);}
static int within(int value,int low,int high){return value<low?low:value>high?high:value;}
static float share(float value,float low){return !(value>=low)?low:value>1.f?1.f:value;}

/* what comes from another machine is only taken as far as it means something here */
static void player_take(sr_link_player *to,const sr_link_player *from)
{
 *to=*from;
 to->model=within(to->model,0,4);to->team=within(to->team,0,3);to->laps=within(to->laps,0,3);
 to->open_circuits=within(to->open_circuits,0,4);to->difficulty=within(to->difficulty,0,2);
 to->automatic=to->automatic!=0;to->opponents=to->opponents!=0;to->ready=to->ready!=0;
 to->steering=to->steering!=0;
 to->setup.steering=within(to->setup.steering,0,4);to->setup.gearing=within(to->setup.gearing,0,4);
 to->setup.tyre=within(to->setup.tyre,-1,2);to->setup.front_spring=within(to->setup.front_spring,0,4);
 to->setup.rear_spring=within(to->setup.rear_spring,0,4);to->setup.brake_balance=within(to->setup.brake_balance,0,4);
 to->fixes=to->fixes!=0;to->physics=rally_physics_of(to->physics);to->count=within(to->count,0,SR_LINK_PLAYERS);
 to->name[3]=0;
 for(int i=0;to->name[i];i++)if(to->name[i]<' ' || to->name[i]>'~')to->name[i]='A';
}
static void controls_take(sr_link_controls *to,const sr_link_controls *from)
{
 *to=*from;
 to->accelerator=share(to->accelerator,0.f);to->brake=share(to->brake,0.f);to->steer=share(to->steer,-1.f);
 to->up=to->up!=0;to->down=to->down!=0;to->analog=to->analog!=0;
 to->kind=within(to->kind,0,SR_STEER_BUTTONS+1);
 to->ticks=within(to->ticks,1,1000);
}

static int find(const sr_link *l,uint32_t who)
{
 for(int i=0;i<l->players;i++)if(l->who[i]==who)return i;
 return -1;
}
static int named(const sr_link_player *p,uint32_t who)
{
 for(int i=0;i<p->count;i++)if(p->who[i]==who)return 1;
 return 0;
}
/* the list is by the machines' numbers: the lowest leads */
static int add(sr_link *l,uint32_t who)
{
 int at=l->players++;
 while(at && l->who[at-1]>who){l->who[at]=l->who[at-1];l->player[at]=l->player[at-1];at--;}
 l->who[at]=who;
 l->player[at]=(sr_link_player){0};
 l->me=find(l,link_me());
 return at;
}
static void take_out(sr_link *l,int at)
{
 l->players--;
 for(int i=at;i<l->players;i++){l->who[i]=l->who[i+1];l->player[i]=l->player[i+1];}
 l->me=find(l,link_me());
}

/* One packet for all, not one each: the host then has it for himself and for the others in the same
   moment, and nobody can be a step further while somebody still waits for this one. */
static void others(const void *bytes,size_t size){link_send(LINK_ALL,bytes,size);}
/* this player's words as they go out */
static void mine_is(sr_link *l,const sr_link_player *mine,int tag,int page)
{
 sr_link_player *p=&l->player[l->me];
 *p=*mine;
 p->tag=tag;p->page=page;p->sequence=l->sequence;
 p->count=l->players;p->fixes=l->fixes;p->physics=l->physics;
 memcpy(p->who,l->who,sizeof p->who);
}

int sr_link_open(sr_link *l)
{
 *l=(sr_link){0};
 if(!link_open())return 0;
 l->open=1;
 add(l,link_me());
 return 1;
}

void sr_link_leave(sr_link *l)
{
 if(l->open){
  const int32_t bye[2]={SR_LINK_BYE,0};
  for(int i=0;i<2;i++)link_send(LINK_ALL,bye,sizeof bye);
  printf("Rally link: left, players=%d steps=%d sent_again=%u\n",l->players,l->step,l->resent);
 }
 link_close();
 *l=(sr_link){0};
}

int sr_link_lobby(sr_link *l,const sr_link_player *mine)
{
 unsigned from;
 union { int32_t tag;sr_link_player p;unsigned char bytes[LINK_PACKET]; } in;
 if(!link_here())return SR_LINK_LEFT;
 mine_is(l,mine,SR_LINK_HELLO,0);
 link_send(LINK_ALL,&l->player[l->me],sizeof(sr_link_player));
 for(size_t size;(size=link_receive(&from,&in,sizeof in));){
  if(size>=sizeof in.tag && in.tag==SR_LINK_BYE){
   const int at=find(l,from);
   if(at>=0 && at!=l->me)take_out(l,at);
   continue;
  }
  if(size!=sizeof in.p || from==link_me())continue;
  sr_link_player p;player_take(&p,&in.p);
  if(p.tag==SR_LINK_HELLO){
   if(p.count>=SR_LINK_PLAYERS && !named(&p,link_me()))return SR_LINK_LEFT;
   int at=find(l,from);
   if(at<0){if(l->players==SR_LINK_PLAYERS)continue;at=add(l,from);}
   l->player[at]=p;
  }else if(p.tag==SR_LINK_START && find(l,from)>=0){
   if(!p.fixes){sr_link_start(l,mine,0,p.physics);return SR_LINK_DONE;}
   if(!named(&p,link_me())){               /* (they play without this one) */
    for(int i=l->players-1;i>=0;i--)if(named(&p,l->who[i]))take_out(l,i);
    continue;
   }
   for(int i=0;i<p.count;i++)if(find(l,p.who[i])<0 && l->players<SR_LINK_PLAYERS)add(l,p.who[i]);
   for(int i=l->players-1;i>=0;i--)if(!named(&p,l->who[i]))take_out(l,i);
   sr_link_start(l,mine,1,p.physics);
   return SR_LINK_DONE;
  }
 }
 return SR_LINK_WAIT;
}

void sr_link_start(sr_link *l,const sr_link_player *mine,int fixes,int physics)
{
 l->started=1;l->fixes=fixes;l->physics=physics;l->busy=0;
 if(fixes)l->sequence=0;
 mine_is(l,mine,SR_LINK_START,0);
 l->last=l->player[l->me];
 link_send(LINK_ALL,&l->player[l->me],sizeof(sr_link_player));
}

int sr_link_meet(sr_link *l,int tag,int page,const sr_link_player *mine)
{
 unsigned from;
 union { int32_t tag;sr_link_player p;unsigned char bytes[LINK_PACKET]; } in;
 if(!l->busy){
  for(int i=0;i<l->players;i++)l->player[i].tag=0;
  mine_is(l,mine,tag,page);
  others(&l->player[l->me],sizeof(sr_link_player));
  l->since=ticks_now();l->busy=1;
 }
 for(;;){
  if(!link_here()){l->busy=0;return SR_LINK_LEFT;}
  const uint32_t now=ticks_now();
  if(now-l->since>10+(now&3)){
   l->since=now;l->resent++;
   others(&l->last,sizeof l->last);
   others(&l->player[l->me],sizeof(sr_link_player));
  }
  int all=0;
  for(;;){
   all=1;
   for(int i=0;i<l->players;i++)
    if(l->player[i].tag!=tag || l->player[i].page!=page || l->player[i].sequence!=l->sequence)all=0;
   if(all)break;
   const size_t size=link_receive(&from,&in,sizeof in);
   if(!size)break;
   const int at=find(l,from);
   if(at<0 || at==l->me)continue;
   if(size>=sizeof in.tag && in.tag==SR_LINK_BYE){l->busy=0;return SR_LINK_LEFT;}
   if(size!=sizeof in.p || in.p.sequence!=l->sequence)continue;
   if(in.tag==SR_LINK_ENTER || in.tag==SR_LINK_PAGE)player_take(&l->player[at],&in.p);
   if(in.tag==SR_LINK_ENTER)l->player[at].key=0;
  }
  if(all){
   l->last=l->player[l->me];l->sequence++;l->busy=0;
   l->physics=l->player[0].physics;
   l->fixes=l->player[0].fixes;            /* (two started in one moment: the first one's rules) */
   return SR_LINK_DONE;
  }
  if(!link_wait())return SR_LINK_WAIT;
 }
}

void sr_link_race_begin(sr_link *l)
{
 l->racing=1;l->step=0;l->gone=0;l->busy=0;
 l->before=(sr_link_controls){0};
}

void sr_link_race_say(sr_link *l,int tag,const sr_link_controls *mine)
{
 sr_link_controls *own=&l->now[l->me];
 if(l->busy)return;
 *own=*mine;own->tag=tag;own->step=l->step;
 l->here=1u<<l->me;l->retries=0;
 others(own,sizeof *own);
 l->since=ticks_now();l->busy=1;
}

int sr_link_race(sr_link *l,int tag,int retries,const sr_link_controls *mine)
{
 const unsigned all=(1u<<l->players)-1;
 unsigned from;
 union { sr_link_controls c;unsigned char bytes[LINK_PACKET]; } in;
 const sr_link_controls *own=&l->now[l->me];
 sr_link_race_say(l,tag,mine);
 for(;;){
  if(!link_here())l->gone|=all&~(1u<<l->me);
  const uint32_t now=ticks_now();
  if(now-l->since>0x28+(now&3)){
   l->since=now;l->resent++;
   if(l->before.tag)others(&l->before,sizeof l->before);
   others(own,sizeof *own);
   if(++l->retries>retries)l->gone|=all&~l->here;
  }
  while(((l->here|l->gone)&all)!=all){
   const size_t size=link_receive(&from,&in,sizeof in);
   if(!size)break;
   const int at=find(l,from);
   if(at<0 || at==l->me || size!=sizeof in.c || in.c.step!=l->step || in.c.frames!=own->frames)continue;
   if(in.c.tag!=SR_LINK_RACE_BEGIN && in.c.tag!=SR_LINK_RACE_FRAME && in.c.tag!=SR_LINK_RACE_END)continue;
   controls_take(&l->now[at],&in.c);
   l->here|=1u<<at;
   if(in.c.tag==SR_LINK_RACE_END)l->gone|=1u<<at;
  }
  if(((l->here|l->gone)&all)==all){
   l->before=*own;l->step++;l->busy=0;
   return SR_LINK_DONE;
  }
  if(!link_wait())return SR_LINK_WAIT;
 }
}

unsigned sr_link_ticks(const sr_link *l)
{
 int i=0;
 while(i<l->me && l->gone>>i&1)i++;
 return (unsigned)l->now[i].ticks;
}

/* STARTL 0x2b207: the players in their order, then the models nobody has, one after another */
int sr_link_roster(const sr_link *l,int models[SR_ENTRANTS])
{
 for(int i=0;i<l->players;i++)models[i]=l->player[i].model;
 if(!l->player[0].opponents)return l->players;
 int next=0;
 for(int i=l->players;i<SR_ENTRANTS;i++){
  int taken=0;
  for(int p=0;p<l->players;p++)if(models[p]==next)taken=1;
  models[i]=taken?models[i&1]:next;
  next=next+1<4?next+1:0;
 }
 return SR_ENTRANTS;
}

/* 0x38663, 0x386a8: the league is also how often its weather may turn; the seed is made of the
 * players and their teams.  0x31ae1: the first grid is the list. */
void sr_link_league_start(sr_link *l,int league)
{
 uint32_t seed=(uint32_t)l->players;
 for(int i=0;i<l->players;i++)seed+=(uint32_t)l->player[i].team;
 l->league=(sr_link_league){.now={.active=1,.league=league,.weather_left=league,.seed=seed}};
 for(int i=0;i<SR_ENTRANTS;i++)l->league.slot[i]=i;
}

/* 0x2b966: the players' cars go into the draw */
int sr_link_league_weather(const sr_link *l,uint32_t *state)
{
 uint32_t cars=0;
 for(int i=0;i<l->players;i++)cars+=(uint32_t)l->player[i].model;
 return sr_championship_draw(&l->league.now,(l->league.now.round+1)*l->league.now.seed+cars,state);
}

int sr_link_league_rank(const sr_link *l,int entrant)
{
 const int *points=l->league.now.points;
 int rank=0;
 for(int i=0;i<l->league.count;i++)if(points[i]>points[entrant] || (points[i]==points[entrant] && i<entrant))rank++;
 return rank;
}

void sr_link_league_begin(sr_link *l)
{
 l->league.over=l->league.taken=0;l->league.wait=4.f;
}

/* 0x238d7: the board may be left four seconds after the last one is in; and nobody races alone */
int sr_link_league_frame(sr_link *l,unsigned finished,unsigned gone,float step)
{
 const unsigned all=(1u<<l->players)-1;
 int staying=0;
 for(int i=0;i<l->players;i++)if(!(gone>>i&1))staying++;
 if(((finished|gone)&all)==all)l->league.over=1;
 if(l->league.over){l->league.wait-=step;if(!(l->league.wait>0.f))l->league.wait=0.f;}
 return staying<2;
}

/* The places as they are when the first one leaves the board.  The original takes them on each
 * machine when that one's player leaves, and computer cars still on their way may have changed
 * places meanwhile: from there on the machines have different standings, and different grids. */
void sr_link_league_places(sr_link *l,const int place[SR_ENTRANTS])
{
 if(l->league.taken && l->fixes)return;
 memcpy(l->league.place,place,sizeof l->league.place);
 l->league.taken=1;
}

/* 0x38a44: the points; those who are gone are the last of the table, which is that much shorter;
 * and the next grid, the first of the standings at its end (0x395b9).  Whoever takes the place of
 * one who is gone has the slot nobody else has. */
int sr_link_league_result(sr_link *l,int count,unsigned left)
{
 static const int points[SR_ENTRANTS]={10,6,3,1,0,0};
 sr_link_league *t=&l->league;
 for(int i=0;i<count;i++){
  if(t->place[i]>=1 && t->place[i]<=SR_ENTRANTS)t->now.points[i]+=points[t->place[i]-1];
  if(i<l->players)memcpy(t->name[i],l->player[i].name,sizeof t->name[i]);
  else snprintf(t->name[i],sizeof t->name[i],"CP%d",i%10);
 }
 t->count=count;
 if(!l->fixes)                                     /* (0x38cde: as many are looked at as are still there) */
  for(int i=0,there=l->players;i<l->players;i++){
   if(i>=there)left&=~(1u<<i);
   if(left>>i&1)there--;
  }
 for(int i=l->players-1;i>=0;i--)if(left>>i&1){
  const int gone=t->now.points[i];
  char name[4];memcpy(name,t->name[i],sizeof name);
  for(int j=i;j+1<t->count;j++){t->now.points[j]=t->now.points[j+1];memcpy(t->name[j],t->name[j+1],sizeof name);}
  t->now.points[t->count-1]=gone;memcpy(t->name[t->count-1],name,sizeof name);
  t->count--;
  take_out(l,i);
 }
 if(t->now.condition && t->now.weather_left)t->now.weather_left--;
 t->now.round++;
 for(int i=0;i<SR_ENTRANTS;i++)if(i<t->count || l->fixes)t->slot[i]=i<t->count?t->count-1-sr_link_league_rank(l,i):i;
 l->racing=0;l->gone=0;l->busy=0;
 return l->players>1;
}
