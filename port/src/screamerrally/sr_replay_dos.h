/* Italian Rally 0x29f14 / 0x2a024. All four software builds and STRT3FX
 * store two 168-byte control descriptions followed by a 380-byte race setup. */
#ifndef OS_RALLY_DOS_REPLAY_H
#define OS_RALLY_DOS_REPLAY_H
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_sim_clock.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { RALLY_DOS_HEADER=724, RALLY_DOS_FRAME=32, RALLY_DOS_CAPACITY=93750 };
typedef struct {
    unsigned count;
    int entrants, pilot, models[6], slots[6], steering_kind;
    rally_choice race;
    float lap_record, race_record, split_record[5];
    unsigned char header[RALLY_DOS_HEADER];
    char filename[16];
    char local_file[1200];
} rally_dos_playback;

static inline int32_t rally_dos_word(const unsigned char *p)
{
    uint32_t u=(uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
    return (int32_t)u;
}

static inline float rally_dos_float(const unsigned char *p)
{
    int32_t bits=rally_dos_word(p);
    float value;
    memcpy(&value,&bits,sizeof value);
    return value;
}

static inline rally_car_setup rally_dos_entrant_setup(const unsigned char *row)
{
    return (rally_car_setup){rally_dos_word(row+20),rally_dos_word(row+24),
        rally_dos_word(row+28),rally_dos_word(row+32),rally_dos_word(row+36),rally_dos_word(row+40)};
}

static inline int rally_dos_header(rally_dos_playback *out,const unsigned char *h,const rally_choice *local,int attack)
{
    const unsigned char *settings=h+344;
    rally_dos_playback d={0};
    d.count=(unsigned)rally_dos_word(h);
    d.pilot=rally_dos_word(h+4);
    d.entrants=rally_dos_word(settings);
    int mode=rally_dos_word(settings+0x120);
    if(!d.count)return 0;
    if(attack){
        if(mode!=4 || d.entrants!=2 || (unsigned)d.pilot>1 || d.count>INT32_MAX)return 0;
    }else if(d.count>=RALLY_DOS_CAPACITY || d.pilot!=0 || d.entrants!=6 || (mode!=1 && mode!=2))return 0;
    const unsigned char *player=settings+16+44*d.pilot;
    d.steering_kind=rally_dos_word(h+8+168*d.pilot+0x40);
    if((unsigned)d.steering_kind>RALLY_STEER_BUTTONS)return 0;
    d.race=*local;
    d.race.mode=attack?RALLY_TIME_ATTACK:mode==1?RALLY_ARCADE:RALLY_CHAMPIONSHIP;
    int circuit=rally_dos_word(settings+4);
    if((unsigned)circuit>=7)return 0;
    d.race.track=circuit+1;
    d.race.condition=rally_dos_word(settings+8);
    d.race.detail=rally_dos_word(settings+12);
    d.race.team=rally_dos_word(player);
    d.race.automatic=rally_dos_word(player+12);
    d.race.setup=rally_dos_entrant_setup(player);
    d.race.laps=rally_dos_word(settings+0x158);
    d.race.difficulty=rally_dos_word(settings+0x15c);
    int damage_enabled=rally_dos_word(settings+0x164);
    if((unsigned)damage_enabled>1)return 0;
    d.race.disable_damage=!damage_enabled;
    d.race.music=rally_dos_word(settings+0x174);
    for(int i=0;i<d.entrants;i++){
        const unsigned char *row=settings+16+44*i;
        d.models[i]=rally_dos_word(row+4);
        d.slots[i]=rally_dos_word(row+16);
        if((unsigned)d.models[i]>=5 || (unsigned)d.slots[i]>=6)return 0;
        if(!attack && i!=d.pilot){
            rally_choice rival=d.race;
            rival.car=d.models[i];
            rival.team=rally_dos_word(row);
            rival.setup=rally_dos_entrant_setup(row);
            if(!rally_choice_valid(&rival))return 0;
        }
    }
    d.race.car=d.models[d.pilot];
    d.race_record=rally_dos_float(settings+0x124);
    d.lap_record=rally_dos_float(settings+0x128);
    if(!rally_choice_valid(&d.race) || !isfinite(d.lap_record) || !isfinite(d.race_record))return 0;
    for(int i=0;i<5;i++){
        d.split_record[i]=rally_dos_float(settings+0x12c+4*i);
        if(!isfinite(d.split_record[i]))return 0;
    }
    memcpy(d.header,h,sizeof d.header);
    *out=d;
    return 1;
}

/* 0x3dc60 publishes the raw controls before the vehicle reads them. The
 * final slot is occupied in the file but never published to the driver. */
typedef struct {
    rally_clock_sample clock;
    int32_t controls[6];
} rally_dos_sample;

typedef struct {
    const unsigned char *records;
    unsigned count, index;
    rally_dos_sample sample;
} rally_dos_cursor;

static inline void rally_dos_unpack(const unsigned char *p,rally_dos_sample *sample)
{
    sample->clock=(rally_clock_sample){rally_dos_float(p),rally_dos_float(p+4)};
    for(int i=0;i<6;i++)sample->controls[i]=rally_dos_word(p+8+4*i);
}

static inline int rally_dos_sample_valid(const rally_dos_sample *sample,const unsigned char *bank)
{
    const rally_clock_sample clock=sample->clock;
    if(!isfinite(clock.step) || clock.step<.02f || clock.step>.2f ||
       !isfinite(clock.elapsed) || clock.elapsed<=0 || clock.elapsed>.3f)return 0;
    for(int i=0;i<6;i++){
        int64_t value=sample->controls[i];
        if(value>=-1023 && value<=1023)continue;
        /* 0x29414 scales an analogue word after clipping. Repeated axis
         * bindings inherit the first assignment's sensitivity. */
        const unsigned char *binding=bank+28*i;
        int kind=rally_dos_word(binding+8);
        if(rally_dos_word(binding)!=1 || rally_dos_word(binding+4)!=1 || (kind!=0 && kind!=2))return 0;
        for(int j=0;j<i;j++){
            const unsigned char *prior=bank+28*j;
            int k=rally_dos_word(prior+8);
            if(rally_dos_word(prior)==1 && rally_dos_word(prior+4)==1 && (k==0 || k==2) &&
               rally_dos_word(prior+12)==rally_dos_word(binding+12) && rally_dos_word(prior+16)==rally_dos_word(binding+16)){
                binding=prior;
                break;
            }
        }
        int64_t sensitivity=rally_dos_word(binding+24);
        if(rally_dos_word(binding+8)!=0 || llabs(value)>1023*llabs(sensitivity)/10 || llabs(value)>214748365)return 0;
    }
    return 1;
}

static inline int rally_dos_advance(rally_dos_cursor *cursor,unsigned *driver_flags)
{
    if(!cursor->count || cursor->index>=cursor->count-1){
        memset(cursor->sample.controls,0,sizeof cursor->sample.controls);
        *driver_flags |= 1;
        return 0;
    }
    rally_dos_unpack(cursor->records+cursor->index*RALLY_DOS_FRAME,&cursor->sample);
    cursor->index++;
    return 1;
}

/* 0x156e8, 0x16336 and 0x1c36a compare the raw sign with word +20
 * of the pedal / shifter binding. Only steering kind 1 adds the right word. */
static inline int rally_dos_magnitude(int value,const unsigned char *binding)
{
    return rally_dos_word(binding+20)==(value<0?-1:1)?abs(value):0;
}

static inline void rally_dos_controls(const rally_dos_playback *d,const rally_dos_sample *sample,
                               rally_car_input *pedals,float *steer)
{
    const unsigned char *bank=d->header+8+168*d->pilot;
    const int32_t *v=sample->controls;
    *pedals=(rally_car_input){fminf(1,rally_dos_magnitude(v[0],bank)/1023.f),
        fminf(1,rally_dos_magnitude(v[1],bank+28)/1023.f),rally_dos_magnitude(v[4],bank+112)!=0,
        rally_dos_magnitude(v[5],bank+140)!=0};
    int direction=-v[2]+(d->steering_kind==RALLY_STEER_KEYS?v[3]:0);
    *steer=fmaxf(-1.f,fminf(1.f,direction/1024.f));
}

/* The live SDL inputs already carry the normalized actions. Reconstruct
 * the signed words consumed with this driver's stored DOS bindings. */
static inline int rally_dos_encode_controls(int32_t words[6],const unsigned char *bank,
                                     const rally_car_input *pedals,float steer,int analog,int left,int right)
{
    int kind=rally_dos_word(bank+64);
    if((unsigned)kind>RALLY_STEER_BUTTONS || analog!=(kind==RALLY_STEER_AXIS))return 0;
    if(!analog && (steer>.3f)-(steer<-.3f)!=left-right)return 0;
    words[0]=(int32_t)lroundf(pedals->accelerator*1023.f);
    words[1]=(int32_t)lroundf(pedals->brake*1023.f);
    words[4]=pedals->gear_up?1023:0;
    words[5]=pedals->gear_down?1023:0;
    const int actions[]={0,1,4,5};
    for(unsigned i=0;i<4;i++){
        int a=actions[i],sign=rally_dos_word(bank+28*a+20);
        if(words[a] && sign!=1 && sign!=-1)return 0;
        words[a]*=sign;
    }
    words[2]=analog?-(int)(steer*1023.f):kind==RALLY_STEER_KEYS?1023*left:1023*(right-left);
    words[3]=kind==RALLY_STEER_KEYS?1023*right:0;
    return 1;
}

/* 0x3db40 and 0x3dd28. Time Attack records into the upper half while the
 * lower half supplies the previous driver's inputs. The last write stops the
 * recorder with its published count still pointing at the final occupied slot. */
typedef struct {
    unsigned char *records;
    unsigned limit,count;
    int active;
} rally_dos_recording;

static inline unsigned rally_dos_slots(size_t available)
{
    if(available>3000000)available=3000000;
    return (unsigned)(available/64)*2;
}

static inline rally_dos_recording rally_dos_begin(unsigned char *storage,unsigned slots,int attack)
{
    if(!storage || slots<200 || slots>RALLY_DOS_CAPACITY)return (rally_dos_recording){0};
    unsigned limit=attack?slots/2:slots;
    return (rally_dos_recording){storage+(attack?limit*RALLY_DOS_FRAME:0),limit,0,1};
}

static inline void rally_dos_store(unsigned char *p,uint32_t word)
{
    for(int i=0;i<4;i++)p[i]=(unsigned char)(word>>(8*i));
}

static inline void rally_dos_store_float(unsigned char *p,float value)
{
    uint32_t bits;
    memcpy(&bits,&value,sizeof bits);
    rally_dos_store(p,bits);
}

static inline void rally_dos_append(rally_dos_recording *r,const rally_dos_sample *sample)
{
    /* The dispatch at 0x3dc48 continues to call the writer while the
     * record mode is enabled. On overflow the index stays on the final
     * slot, whose contents change, and the result is ineligible to save. */
    if(!r->records)return;
    unsigned char *record=r->records+RALLY_DOS_FRAME*r->count;
    rally_dos_store_float(record,sample->clock.step);
    rally_dos_store_float(record+4,sample->clock.elapsed);
    for(int i=0;i<6;i++)rally_dos_store(record+8+4*i,(uint32_t)sample->controls[i]);
    if(r->count+1==r->limit)r->active=0;
    else r->count++;
}

/* 0x2bac1..0x2bb69. A custom Championship setup writes only entrant
 * zero. The other five constructors see their preceding 24-byte records. */
static inline rally_car_setup rally_dos_ranked_setup(const rally_profile *profile,const rally_choice *race,
                                              int entrant,const unsigned char *prior_rows)
{
    if(race->mode==RALLY_CHAMPIONSHIP){
        if(!entrant)return race->setup;
        if(prior_rows && profile->selected_setup[profile->choice.team][race->car])
            return rally_dos_entrant_setup(prior_rows+44*entrant);
    }
    return (rally_car_setup){2,2,-1,2,2,2};
}

/* STARTL 0x2b1f7 / 0x2b94f. A solo Championship can select a saved
 * garage setup for the driver. Arcade initializes all six to Standard. */
static inline void rally_dos_ranked_header(unsigned char *h,const unsigned char bank[168],
                                    const rally_profile *profile,const rally_choice *race,
                                    const int models[6],float total,float lap,const unsigned char *prior_settings)
{
    memset(h,0,RALLY_DOS_HEADER);
    memcpy(h+8,bank,168);
    memcpy(h+176,bank,168);
    unsigned char *settings=h+344;
    const unsigned char *prior_rows=prior_settings?prior_settings+16:NULL;
    if(prior_settings){
        memcpy(settings+0x12c,prior_settings+0x12c,0x2c);
        settings[0x144]=0;
        memcpy(settings+0x160,prior_settings+0x160,4);
    }
    rally_dos_store(settings,6);
    rally_dos_store(settings+4,race->track-1);
    rally_dos_store(settings+8,race->condition);
    rally_dos_store(settings+12,race->detail);
    for(int i=0;i<6;i++){
        unsigned char *row=settings+16+44*i;
        rally_dos_store(row+4,models[i]);
        if(i){
            row[8]='C';row[9]='P';row[10]='0'+i;
            if(prior_rows)memcpy(row+12,prior_rows+44*i+12,4);
        }
        else {
            if(prior_rows)memcpy(row+8,prior_rows+8,4);
            size_t length=strnlen(profile->name,3);
            memcpy(row+8,profile->name,length);
            row[8+length]=0;
            rally_dos_store(row+12,race->automatic);
        }
        if(prior_rows)memcpy(row+16,prior_rows+44*i+16,4);
        else rally_dos_store(row+16,5-i);
        rally_car_setup setup=rally_dos_ranked_setup(profile,race,i,prior_rows);
        const int values[]={setup.steering,setup.gearing,setup.tyre,setup.front_spring,
                            setup.rear_spring,setup.brake_balance};
        for(int j=0;j<6;j++)rally_dos_store(row+20+4*j,values[j]);
    }
    rally_dos_store(settings+0x120,race->mode==RALLY_CHAMPIONSHIP?2:1);
    rally_dos_store_float(settings+0x124,total);
    rally_dos_store_float(settings+0x128,lap);
    rally_dos_store(settings+0x158,race->laps);
    rally_dos_store(settings+0x15c,race->difficulty);
    rally_dos_store(settings+0x164,!race->disable_damage);
    memcpy(settings+0x168,profile->scores.data+0x74,4);
    memcpy(settings+0x16c,profile->scores.data+0x6c,8);
    rally_dos_store(settings+0x174,race->music);
    memcpy(settings+0x178,profile->scores.data+0x78,4);
}

/* Shared DOS menu state persists even across races which never record a
 * replay. 0x31e44 updates the attract models and tuning. 0x2af24 writes
 * names for the two Battle players and leaves all names alone in Free Drive. */
static inline void rally_dos_unrecorded_rows(unsigned char rows[264],const rally_profile *p,
                                      const rally_choice *race,const int models[6],int entrants,
                                      int attract,const rally_battle_start *battle)
{
    int custom=!attract && !battle && p->selected_setup[p->choice.team][race->car];
    for(int i=0;i<6;i++){
        unsigned char *row=rows+44*i;
        rally_dos_store(row,0);
        rally_dos_store(row+4,models[i]);
        if(i<entrants)rally_dos_store(row+16,entrants-1-i);
        if(battle && i<2){
            memcpy(row+8,battle->names[i],strnlen(battle->names[i],3)+1);
            rally_dos_store(row+12,battle->automatic[i]);
        }else if(!attract && !i)rally_dos_store(row+12,race->automatic);
        if(!i || !custom){
            rally_car_setup setup=custom?race->setup:(rally_car_setup){2,2,-1,2,2,2};
            const int values[]={setup.steering,setup.gearing,setup.tyre,setup.front_spring,
                                setup.rear_spring,setup.brake_balance};
            for(int j=0;j<6;j++)rally_dos_store(row+20+4*j,values[j]);
        }
    }
}

/* 0x2c2b1 prepares the current driver in row zero. On loading a ghost,
 * 0x2a0fb moves that row into the free seat and keeps the winner's bank.
 * The grid indices in the saved description precede the live grid rebuild. */
static inline void rally_dos_attack_header(unsigned char *h,const unsigned char bank[168],
                                    const rally_profile *profile,const rally_choice *race,
                                    const int models[6],float total,float lap,const float splits[5],
                                    const unsigned char *prior_settings,const rally_dos_playback *ghost)
{
    rally_dos_ranked_header(h,bank,profile,race,models,total,lap,prior_settings);
    const unsigned char *prior_rows=prior_settings?prior_settings+16:NULL;
    unsigned char *settings=h+344;
    int custom=profile->selected_setup[profile->choice.team][race->car];
    for(int i=0;i<6;i++){
        unsigned char *row=settings+16+44*i;
        if(prior_rows){
            if(i)memcpy(row+8,prior_rows+44*i+8,8);
            if(i && custom)memcpy(row+20,prior_rows+44*i+20,24);
        }else if(i)memset(row+8,0,8);
    }
    const rally_car_setup *setup=&race->setup;
    const int values[]={setup->steering,setup->gearing,setup->tyre,setup->front_spring,
                        setup->rear_spring,setup->brake_balance};
    for(int i=0;i<6;i++)rally_dos_store(settings+36+4*i,values[i]);
    rally_dos_store(settings,2);
    rally_dos_store(settings+0x120,4);
    rally_dos_store(settings+0x160,!race->hide_ghost);
    for(int i=0;i<5;i++)rally_dos_store_float(settings+0x12c+4*i,splits[i]);
    /* The race initializer normalizes unsupported CD-track selections to 2. */
    unsigned camera=(unsigned)rally_dos_word(settings+0x178);
    if(camera<2 || (camera>4 && camera!=6))rally_dos_store(settings+0x178,2);
    if(ghost && ghost->count){
        int saved=ghost->pilot,live=1-saved;
        unsigned char driver[44];
        memcpy(driver,settings+16,sizeof driver);
        memcpy(h+8+168*saved,ghost->header+8+168*saved,168);
        const unsigned char *original=ghost->header+344;
        memcpy(settings+16,original+16,264);
        memcpy(settings+16+44*live,driver,sizeof driver);
        memcpy(settings+0x12c,original+0x12c,0x2c);
        rally_dos_store(h+4,live);
    }
    memcpy(settings+0x144,"attack0",8);
    settings[0x14a]=(unsigned char)('0'+race->track-1);
}
#endif
