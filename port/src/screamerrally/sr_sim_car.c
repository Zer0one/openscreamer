/* Hand-written Rally equations. Evidence and reference-test boundaries:
 * docs/assessment/SCREAMER_RALLY_PHYSICS.md. Preserve every float store and the
 * order of double operations (x87 precision control = 53 bits); do not use FMA.
 * No memory-image adapter, interpreter or generated program code is linked. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_race_camera.h"
#include <ctype.h>
#include <errno.h>
#include <locale.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <xlocale.h>
#endif

/* A Libretro/frontend host may use comma-decimal UI locales. Parse content in
 * its own C numeric locale without changing any process-wide locale state. */
#ifdef _WIN32
typedef _locale_t rally_numeric_locale;
#define numeric_create() _create_locale(LC_NUMERIC,"C")
#define numeric_free(l) _free_locale(l)
#define numeric_double(s,e,l) _strtod_l(s,e,l)
#else
typedef locale_t rally_numeric_locale;
#define numeric_create() newlocale(LC_NUMERIC_MASK,"C",(locale_t)0)
#define numeric_free(l) freelocale(l)
#define numeric_double(s,e,l) strtod_l(s,e,l)
#endif

static int spec_valid(const rally_car_spec *p)
{
    if (!p || !isfinite(p->top_speed) || p->top_speed <= 0 ||
        !isfinite(p->max_rpm) || p->max_rpm <= 0 ||
        p->automatic < 0 || p->automatic > 1 || p->gears < 1 || p->gears > RALLY_GEARS ||
        !isfinite(p->max_steer) || !isfinite(p->acceleration) || !isfinite(p->grip) ||
        !isfinite(p->alignment) || !isfinite(p->brake_ratio) ||
        p->brake_ratio < 0 || p->brake_ratio > 1 ||
        p->spring < INT32_MIN+10 || p->spring > INT32_MAX-10 ||
        p->extension < INT32_MIN+10 || p->extension > INT32_MAX-10) return 0;
    for (int i=0;i<4;i++)
        if (!isfinite(p->wheel_grip[i]) || !isfinite(p->drive_share[i])) return 0;
    return 1;
}

static int specs_read(const char *text, size_t size, rally_car_spec out[RALLY_CAR_SPECS],
                      rally_numeric_locale numeric)
{
    if (!text || !out) return 0;
    rally_car_spec rows[RALLY_CAR_SPECS];
    /* Decode explicitly: the public structure's ABI is not the file format. */
    uint32_t words[22];
    int in=0, at=0, count=0;
    size_t pos=0;
    while (pos<size) {
        if (isspace((unsigned char)text[pos])) { pos++; continue; }
        if (text[pos]=='*') { while(pos<size && text[pos]!='\n')pos++; continue; }
        size_t begin=pos;
        while(pos<size && !isspace((unsigned char)text[pos]) && text[pos]!='*')pos++;
        size_t n=pos-begin;
        if (!in) { if(n==10 && !memcmp(text+begin,"CAR_PARAMS",10))in=1; continue; }
        if(n==8 && !memcmp(text+begin,"END_LIST",8)) {
            if(at || !count)return 0;
            memcpy(out,rows,(size_t)count*sizeof *out);return count;
        }
        if(n<2 || n>=64 || count>=RALLY_CAR_SPECS)return 0;
        char token[64], *end;
        memcpy(token,text+begin,n);token[n]=0;
        int integer=(at==2 || at==3 || at>=17);
        errno=0;
        if(integer) {
            if(token[0]!='d')return 0;
            long v=strtol(token+1,&end,10);
            if(end!=token+n || errno==ERANGE || v<INT32_MIN || v>INT32_MAX)return 0;
            words[at]=(uint32_t)(int32_t)v;
        } else {
            if(token[0]!='f')return 0;
            /* The original loader parses a double, then stores a float. */
            double d=numeric_double(token+1,&end,numeric);float v=(float)d;
            if(end!=token+n || errno==ERANGE || !isfinite(v))return 0;
            memcpy(words+at,&v,4);
        }
        if(++at==22) {
            rally_car_spec *p=rows+count;
#define RF(field, index) memcpy(&p->field,words+(index),sizeof p->field)
            RF(top_speed,0);RF(max_rpm,1);RF(automatic,2);RF(gears,3);
            RF(max_steer,4);RF(acceleration,5);RF(grip,6);
            RF(wheel_grip,7);RF(drive_share,11);RF(alignment,15);RF(brake_ratio,16);
            RF(spring,17);RF(ride_height,18);RF(extension,19);RF(camera_back,20);RF(camera_height,21);
#undef RF
            if(!spec_valid(p))return 0;
            count++;at=0;
        }
    }
    return 0;                       /* truncated section, including missing END_LIST */
}

int rally_car_specs_read(const char *text, size_t size, rally_car_spec out[RALLY_CAR_SPECS])
{
    if(!text || !out)return 0;
    rally_numeric_locale numeric=numeric_create();
    if(!numeric)return 0;
    int rows=specs_read(text,size,out,numeric);
    numeric_free(numeric);return rows;
}

int rally_decimal_read(const char *text,size_t size,float *value)
{
    if(!text || !value || !size || size>=64 || memchr(text,0,size))return 0;
    char token[64],*end;memcpy(token,text,size);token[size]=0;
    rally_numeric_locale numeric=numeric_create();if(!numeric)return 0;
    errno=0;double d=numeric_double(token,&end,numeric);int valid=end==token+size && errno!=ERANGE;
    numeric_free(numeric);float v=(float)d;
    if(!valid || !isfinite(v))return 0;*value=v;return 1;
}

int rally_car_tune_ai(rally_car_tuning*out,const rally_car_spec*base,const rally_car_setup*setup,int track,const int preferred[3],unsigned mode)
{
 if(!out || !base || !setup || !preferred || track<0 || track>6)return 0;
 rally_car_setup request=*setup;
 int tyre=request.tyre;static const int track_tyre[7]={1,2,2,1,1,2,1};
 if(tyre<0)tyre=track_tyre[track];if(tyre>2)return 0;
 if(base->drive_share[3]>.8)request.steering=1;
 if(!(mode&1)) {
  request.gearing=preferred[tyre];request.front_spring=4;
  request.rear_spring=fabs((double)base->drive_share[3]-base->drive_share[2])>.4?3:4;
  request.steering=4;
 }
 return rally_car_tune(out,base,&request,track,preferred,0);
}
int rally_car_tune(rally_car_tuning *out, const rally_car_spec *base,
                   const rally_car_setup *setup, int track,
                   const int preferred_gearing[3], int digital_steering)
{
    if(!out || !spec_valid(base) || !setup || !preferred_gearing || track<0 || track>6 ||
       setup->steering<0 || setup->steering>4 || setup->gearing<0 || setup->gearing>4 ||
       setup->tyre< -1 || setup->tyre>2 || setup->front_spring<0 || setup->front_spring>4 ||
       setup->rear_spring<0 || setup->rear_spring>4 || setup->brake_balance<0 || setup->brake_balance>4)return 0;
    for(int i=0;i<3;i++)if(preferred_gearing[i]<0 || preferred_gearing[i]>4)return 0;
    static const int track_tyre[7]={1,2,2,1,1,2,1}, tyre_gearing[3]={0,3,6};
    rally_car_tuning t={0};t.spec=*base;
    t.tyre=setup->tyre<0?track_tyre[track]:setup->tyre;
    t.engine_strength=1.f;
    t.spec.grip=(float)((1.1-fabs((double)(preferred_gearing[t.tyre]-setup->gearing))*.05)*(double)base->grip);
    const float spring_step=fabs((double)base->drive_share[3]-base->drive_share[2])>.4?.005f:.01f;
    int front=2-setup->front_spring, rear=2-setup->rear_spring;
    t.spec.wheel_grip[0]=(float)((double)front*spring_step+base->wheel_grip[0]);
    t.spec.wheel_grip[2]=t.spec.wheel_grip[0];
    t.spec.wheel_grip[1]=(float)((double)rear*spring_step+base->wheel_grip[1]);
    t.spec.wheel_grip[3]=t.spec.wheel_grip[1];
    for(int i=0;i<4;i++) {
        int adjust=(i&1)?rear:front;
        t.spring[i]=base->spring+adjust*5;
        t.extension[i]=(float)(base->extension+adjust*5);
    }
    t.spec.top_speed=(float)((double)base->top_speed*1.12);
    t.spec.top_speed=(float)((double)(setup->gearing-2-tyre_gearing[t.tyre])+t.spec.top_speed);
    t.spec.max_steer=(float)(((double)(setup->steering-2)*.15+.7)*(double)base->max_steer);
    if(!digital_steering)t.spec.max_steer=(float)((double)t.spec.max_steer*1.3);
    t.spec.brake_ratio=(float)((double)setup->brake_balance*.25);
    t.spring_average=(float)((double)(setup->front_spring+setup->rear_spring)*.5);
    if(!spec_valid(&t.spec))return 0;
    *out=t;return 1;
}

static const float gear_ratio[RALLY_GEARS+1]={2.5f,2.5f,1.6f,1.2f,1.f};
static void change_gear(rally_powertrain *s, const rally_car_spec *p, int by)
{
    int gear=s->gear+by;
    if(gear<0 || gear>p->gears || !by || s->shift_time>0)return;
    s->gear=gear;
    double rpm=(double)gear_ratio[gear]*.7;
    rpm*=p->max_rpm;rpm*=(double)s->wheel_speed/p->top_speed;
    rpm+=(double)s->rpm*.3;
    s->rpm=(float)rpm;s->shift_time=.5f;
}

static int input_valid(const rally_car_input *i)
{
    return i && isfinite(i->accelerator) && i->accelerator>=0 && i->accelerator<=1 &&
           isfinite(i->brake) && i->brake>=0 && i->brake<=1 &&
           (i->gear_up==0 || i->gear_up==1) && (i->gear_down==0 || i->gear_down==1);
}

int rally_engine_step(rally_powertrain *state, const rally_car_tuning *t,
                      const rally_engine_feedback *f, const rally_car_input *input,
                      float step, float raw_step, int race_started)
{
    if(!state || !t || !spec_valid(&t->spec) || !f || !input_valid(input) ||
       !isfinite(step) || step<0 || step>1 || !isfinite(raw_step) || raw_step<0 || raw_step>1 ||
       !isfinite(f->speed) || !isfinite(f->slip_angle) || !isfinite(f->wheel_grip) ||
       !isfinite(f->damage) || !isfinite(f->throttle_gate) || !isfinite(f->cpu_handicap) ||
       !isfinite(t->engine_strength) || t->engine_strength<0 ||
       state->gear<0 || state->gear>t->spec.gears || !isfinite(state->rpm) ||
       !isfinite(state->shift_time) || !isfinite(state->wheel_speed) ||
       /* Original AI policy may retain a negative throttle for the next
        * engine stage. Physical input is independently bounded above. */
       !isfinite(state->accelerator) || state->accelerator>1)return 0;
    const rally_car_spec *p=&t->spec;
    rally_powertrain s=*state;
    if(p->automatic)s.shift_time=fmaxf(0.f,(float)((double)s.shift_time-raw_step));
    if(!race_started)s.gear=0;
    else if(!p->automatic) {
        if(input->gear_up)change_gear(&s,p,1);
        else if(input->gear_down)change_gear(&s,p,-1);
        else s.shift_time=0;
    } else {
        if(!s.gear){s.gear=1;s.shift_time=.5f;}
        double grip=(double)s.accelerator*.1;
        if(s.rpm>(double)p->max_rpm*.8-grip) {
            if(f->throttle_gate==1.f && fabs((double)f->wheel_grip)>.89)change_gear(&s,p,1);
        } else if(s.rpm<(double)p->max_rpm*.55+grip && s.gear>1 && f->throttle_gate==1.f)
            change_gear(&s,p,-1);
    }
    if(s.rpm>(double)p->max_rpm*1.1)s.rpm=(float)((double)p->max_rpm*1.1);
    double ratio=gear_ratio[s.gear];
    if(s.gear && f->throttle_gate>0) {
        double w=(double)step*4.f;w*=fabs((double)f->wheel_grip);if(w>=1)w=1;
        float wf=(float)w;
        double target=w*f->speed;
        target*=fabs(cos((double)f->slip_angle));target*=(double)p->max_rpm/p->top_speed;target*=ratio;
        s.rpm=(float)(target+(1.-wf)*s.rpm);
    }
    float fraction=(float)((double)s.rpm/p->max_rpm);
    double curve=ratio*.22+((double)fraction*(s.gear?1.6:1.5)-1.);
    float pull=(float)((1.-curve*curve)*(ratio*ratio)*.8);
    if(pull<0)pull=(float)((double)pull*2.f);
    float damage=(float)((double)f->damage-1.f);if(damage<=0)damage=0;
    double force=(double)pull*p->max_rpm;force*=s.accelerator;force*=t->engine_strength;
    float engine=(float)(force*(1.-(double)damage*.3));
    float load=0;
    if(s.gear) {
        double l=ratio*.5;l*=f->wheel_grip;l*=f->throttle_gate;l*=p->max_rpm;l*=f->speed;l/=p->top_speed;
        load=(float)l;
    }
    load=(float)((double)p->max_rpm*.2+load);
    s.rpm=(float)(((double)engine-load)*step+s.rpm);
    if(s.rpm<0)s.rpm=0;
    else {
        double cap=(double)p->max_rpm*(f->throttle_gate>0?.98:1.);
        if(s.rpm>cap)s.rpm=(float)cap;
    }
    if(!s.gear)s.wheel_speed=f->speed;
    else {
        if(f->throttle_gate>0) {
            s.wheel_speed=(float)(((double)p->top_speed/p->max_rpm)*((double)s.rpm/ratio));
            if(f->speed_penalty)s.wheel_speed=(float)((double)s.wheel_speed-2.5f);
            /* 0x1c7b8 uses the current ranking handicap on driven wheels. */
            s.wheel_speed-=f->cpu_handicap;
        }
        if(s.wheel_speed<10.f && s.accelerator<.1)s.wheel_speed=0;
    }
    if(s.rpm>p->max_rpm)s.rpm=p->max_rpm;
    else if(s.rpm<0)s.rpm=0;
    if(!isfinite(s.rpm) || !isfinite(s.wheel_speed))return 0;
    *state=s;return 1;
}

int rally_car_pedals(rally_powertrain *s, const rally_car_tuning *t, const rally_car_input *i)
{
    if(!s || !t || !spec_valid(&t->spec) || !input_valid(i))return 0;
    double front=(double)i->brake*t->spec.brake_ratio;
    s->accelerator=i->accelerator;
    s->front_brake=(float)front;
    s->rear_brake=(float)((double)i->brake-front);
    return 1;
}

int rally_steering_step(rally_steering *state, rally_powertrain *pedals,
                        const rally_car_tuning *t, const rally_engine_feedback *f,
                        const rally_steering_input *i)
{
    if(!state || !pedals || !t || !spec_valid(&t->spec) || !f || !i ||
       !isfinite(state->angle) || !isfinite(state->requested) ||
       !isfinite(pedals->accelerator) || pedals->accelerator<0 || pedals->accelerator>1 ||
       !isfinite(f->speed) || f->speed<0 || !isfinite(f->slip_angle) ||
       !isfinite(i->direction) || i->direction< -1 || i->direction>1 ||
       !isfinite(i->travel) || i->travel<=0 ||
       !isfinite(i->easing) || i->easing<0 || i->easing>1 ||
       i->kind<RALLY_STEER_AXIS || i->kind>RALLY_STEER_BUTTONS)return 0;
    rally_steering s=*state;
    if(i->direction==0)s.requested=0;
    else if(i->kind==RALLY_STEER_AXIS) {
        float x=(float)((double)i->direction/i->travel);
        if(x<=-1)x=-1;else if(x>=1)x=1;
        double request;
        if(fabs((double)x)<.6)request=(double)x*.5;
        else request=((fabs((double)x)-.6)*1.7+.3)*(x<0?-1:1);
        s.requested=(float)(request*t->spec.max_steer);
        if(s.requested>t->spec.max_steer)s.requested=t->spec.max_steer;
        else if(s.requested< -t->spec.max_steer)s.requested=-t->spec.max_steer;
    } else if(i->kind==RALLY_STEER_KEYS) {
        s.requested=(i->direction>0?-1.f:1.f)*t->spec.max_steer;
    } else {
        s.requested=fabs((double)i->direction)<.5?0.f:(i->direction<0?-1.f:1.f)*t->spec.max_steer;
    }
    double c=cos((double)f->slip_angle);
    double grip=pow(fabs(c),4.);
    double target=(double)f->speed*4.f;target/=t->spec.top_speed;target+=2.f;
    target=(double)s.requested/target;
    target*=(1.6-(double)pedals->accelerator*.6);target*=grip;
    float angle=(float)target;
    if((double)f->slip_angle*angle>0)angle=(float)((1.+fabs(sin((double)f->slip_angle))*1.5)*angle);
    s.angle=(float)(((double)s.angle-angle)*i->easing+angle);
    if(!isfinite(s.angle))return 0;
    if(i->crashed) {
        s.angle=s.requested=0;
        pedals->accelerator=0;pedals->front_brake=0;pedals->rear_brake=1;
    }
    *state=s;return 1;
}

int rally_wheel_contacts(rally_wheel_contact state[4],
                         const rally_wheel_position p[4],
                         const rally_ground_sample ground[4])
{
    if(!state || !p || !ground)return 0;
    rally_wheel_contact c[4];memcpy(c,state,sizeof c);
    int indices[4],count=0;float sum=0;
    for(int i=0;i<4;i++) {
        if(!isfinite(p[i].x) || !isfinite(p[i].y) ||
           ground[i].found<0 || ground[i].found>1)return 0;
        c[i].touching=ground[i].found;
        if(ground[i].found) {
            if(ground[i].height< -10000000 || ground[i].height>10000000)return 0;
            indices[count++]=i;c[i].height=ground[i].height;c[i].kind=ground[i].kind;
            for(int j=0;j<3;j++)c[i].normal[j]=(float)ground[i].normal[j];
            sum=(float)((double)ground[i].height+sum);
        }
    }
    if(count && count<3) {
        float average=(float)((double)sum/count);
        for(int i=0;i<4;i++)if(!c[i].touching){c[i].touching=1;c[i].height=(int)average;}
    } else if(count==3) {
        int a=indices[0],b=indices[1],d=indices[2],missing=6-a-b-d;
        float ax=(float)((double)p[b].x-p[a].x), az=(float)((double)p[b].y-p[a].y);
        float ay=(float)(c[b].height-c[a].height);
        float bx=(float)((double)p[d].x-p[a].x), bz=(float)((double)p[d].y-p[a].y);
        float by=(float)(c[d].height-c[a].height);
        float nx=(float)((double)ay*bz-(double)az*by);
        float ny=(float)((double)az*bx-(double)ax*bz);
        float nz=(float)((double)ax*by-(double)ay*bx);
        float length=(float)sqrt((double)ny*ny+(double)nx*nx+(double)nz*nz);
        if(!length)return 0;
        float inv=(float)(1./length);
        nx=(float)((double)nx*inv);ny=(float)((double)ny*inv);nz=(float)((double)nz*inv);
        if(!ny)return 0;
        double dx=(double)p[missing].x-p[a].x,dz=(double)p[missing].y-p[a].y;
        double height=c[a].height-(dx*nx+dz*nz)/ny;
        if(!isfinite(height) || height<INT32_MIN || height>INT32_MAX)return 0;
        c[missing].height=(int)height;c[missing].touching=1;
    }
    memcpy(state,c,sizeof c);return 1;
}

static int rally_track_depth_nan(float value)
{
    uint32_t bits;
    memcpy(&bits,&value,sizeof bits);
    return bits==UINT32_C(0xffff3cb0);
}

int rally_suspension_step(rally_suspension *state,const rally_wheel_contact contact[4],
                          const rally_suspension_input *in)
{
    if(!state || !contact || !in || !isfinite(in->step) || in->step<0 || in->step>.2f ||
       !isfinite(in->speed) || !isfinite(in->top_speed) || in->top_speed<1 ||
       !isfinite(in->softness) || in->softness<0 || in->softness>10 || !isfinite(in->slip))return 0;
    for(int j=0;j<100;j++)
        if(!isfinite(in->easing[j]) || in->easing[j]<0 || in->easing[j]>1)return 0;
    rally_suspension s=*state;s.body_height=0;s.mean_length=0;s.grounded=0;
    for(int i=0;i<4;i++) {
        rally_spring *w=&s.wheel[i];
        if(!isfinite(w->vertical_speed) ||
           (!isfinite(w->length) && !rally_track_depth_nan(w->length)) || !isfinite(w->rest) || fabs((double)w->rest)>10000 ||
           !isfinite(w->travel) || w->travel<0 || w->travel>10000 || !isfinite(w->corner_height) ||
           contact[i].height< -10000000 || contact[i].height>10000000 ||
           in->rough_mask[i]<0 || in->rough_mask[i]>65535 ||
           in->skid_height[i]< -1000000 || in->skid_height[i]>1000000 ||
           in->spring_rate[i]<0 || in->spring_rate[i]>=200)return 0;
        int was=w->height,bump=0,ground=contact[i].height;
        if(!contact[i].touching)w->bump=0;
        else {
            unsigned phase=(unsigned)in->rough_phase[i];
            int rough=(int)(phase&(unsigned)in->rough_mask[i]);
            if(phase&2)rough=-rough;
            double b=(double)in->speed/in->top_speed*rough;
            bump=rally_trunc_i32(b);
            w->bump=rally_trunc_i32((1.-(double)in->softness*(double).1f)*bump);
            bump=rally_sub_i32(bump,w->bump);
        }
        ground=(int32_t)((uint32_t)ground+(uint32_t)bump);
        double vertical_speed=(double)w->vertical_speed-(double)in->step*5886.;
        w->vertical_speed=(float)vertical_speed;
        double low=((double)ground+w->rest)-w->travel;
        w->height=rally_trunc_i32(vertical_speed*in->step+was);
        if(w->height<low)w->height=rally_trunc_i32(low);
        int32_t relative=rally_sub_i32(w->height,ground);
        double high=(double)(float)((double)ground+(float)((double)w->travel*.2))+w->rest;
        float extended=(float)((double)w->travel*.2+w->rest);
        if(w->height>=high) {
            w->touching=0;w->length=(float)(((double)w->length-extended)*in->easing[80]+extended);
        } else {
            w->touching=1;
            if((double)relative<w->rest) {
                int rate=in->spring_rate[i];
                if(rate>=100 && !(rate==114 && rally_track_depth_nan(in->easing[rate])) &&
                   (!isfinite(in->easing[rate]) || in->easing[rate]<0))return 0;
                w->length=(float)relative;
                w->length=(float)(((double)w->length-w->rest)*in->easing[in->spring_rate[i]]+w->rest);
                w->height=rally_trunc_i32((double)ground+w->length);
            } else {
                w->length=(float)(((double)w->length-extended)*in->easing[80]+extended);
                if((float)relative<w->length)w->length=(float)relative;
            }
        }
        s.grounded=(float)((double)s.grounded+w->touching);
        float rise=(float)((double)(float)((double)w->corner_height-(float)w->height)+(float)(w->bump/2));
        float held=rise<=-w->travel?-w->travel:rise>=w->travel?w->travel:(float)rise;
        w->bump=(int)held;w->corner_height=(float)w->height;
        if(fabs((double)in->slip)<.01)w->corner_height=(float)((double)w->corner_height+in->skid_height[i]);
        /* STARTL 0x1a196 accumulates from integer memory and truncates
         * each sum directly from x87, including below sea level. */
        s.body_height=rally_trunc_i32(((double)w->height-w->length)+s.body_height);
        s.mean_length=rally_trunc_i32((double)s.mean_length+w->length);
        if(!in->suppress_upward)w->vertical_speed=in->step>0?(float)((double)rally_sub_i32(w->height,was)/in->step):0;
        else if(w->vertical_speed>0)w->vertical_speed=0;
        if(contact[i].touching && in->previous_contact[i]!=1)w->vertical_speed=0;
    }
    s.body_height=(int)((double)s.body_height*.25);s.mean_length=(int)((double)s.mean_length*.25);
    s.grounded=(float)((double)s.grounded*.25);
    s.mean_ground=(int)(((double)contact[3].height+contact[0].height+contact[2].height+contact[1].height)*.25);
    *state=s;return 1;
}

/* Wheel-force equations adapted from the fork's hand-written S2 routine,
 * with Rally float comparisons; original x86 reference checked separately. */
static uint32_t float_bits(float v){uint32_t b;memcpy(&b,&v,4);return b;}
static int float_zero(float v){return (float_bits(v)&0x7fffffff)==0;}
static float ground_angle(float x,float z){float a=z?(float)atan(fabs((double)x/z)):1.5707964f;if(z>0)a=(float)((double)3.14159274f-a);if(x<0)a=(float)((double)6.28318548f-a);return a;}
static float tyre_math(rally_tyre_state *out, const rally_tyre_input *in,rally_physics physics)
{
    int wheel=in->wheel;float angle=in->angle;
    typedef double ld;
    const float s = (float)sin((ld)angle), c = (float)-cos((ld)angle), y0 = 0.0f;
    const float dt = in->step;
    float V[3] = { in->velocity[0], in->velocity[1], in->velocity[2] }, N[3] = { 0.0f, 0.0f, 0.0f };
    {
        const float len = (float)sqrt((double)((ld)in->normal[1] * in->normal[1] + (ld)in->normal[0] * in->normal[0] + (ld)in->normal[2] * in->normal[2]));
        if (!float_zero(len)) { const float inv = (float)(1.0L / len); for (uint32_t k = 0; k < 3; k++) N[k] = (float)((ld)in->normal[k] * inv); }
    }
    V[0] = (float)(double)((((((ld)fabsf(s) * N[0]) * (double)0.8) * (double)9.81) * (double)400.0) * dt + (double)V[0]);
    V[2] = (float)(double)((((((ld)fabsf(c) * N[2]) * (double)0.8) * (double)9.81) * (double)400.0) * dt + (double)V[2]);
    float A[3] = { 0.0f, 0.0f, 0.0f }, B[3] = { 0.0f, 0.0f, 0.0f };
    const float lenV = (float)sqrt((double)((ld)V[1] * V[1] + (ld)V[0] * V[0] + (ld)V[2] * V[2]));
    if (!(0.0f >= lenV)) {
        const double dot=(double)V[2]*c+(double)V[0]*s+(double)V[1]*y0;
        A[0] = (float)((ld)s * dot); A[1] = (float)((ld)y0 * dot); A[2] = (float)((ld)c * dot);
        B[0] = (float)((ld)V[0] - A[0]); B[2] = (float)((ld)V[2] - A[2]);
    }
    float lenA = (float)sqrt((double)((ld)A[1] * A[1] + (ld)A[0] * A[0] + (ld)A[2] * A[2]));
    const float top = in->gear > 0 ? (float)((ld)in->wheel_speed * 111.0f) : lenA;
    const float rel = (float)rally_physics_difference(physics,ground_angle(A[0], A[2]), in->heading);
    if (!(rel >= -(float)1.57079637f) || rel > (float)1.57079637f) lenA = -lenA;
    const float thr = in->gear == 0 ? (float)((ld)in->front_brake * (double)0.3 - in->side_slip)
                                             : (float)((ld)in->accelerator * in->front_brake * (double)0.3 - in->side_slip);
    const float knock = 0.0L >= (ld)in->damage + -1.0f ? 0.0f : (float)((ld)in->damage + -1.0f);
    const ld spring = (1.0L - (ld)knock * (double)0.2) * in->wheel_grip;
    const double x=wheel==2 || wheel==0?spring+thr:spring-thr;
    float g=(float)(1.-(double)x*in->surface_grip*in->grip*dt);
    if(g<0)g=0;
    if (0.0f > lenA) {
        lenA=(float)((double)lenA*in->reverse_easing);
    }
    float v = (float)((1.0L - g) * lenA + (ld)top * g);
    /* The brake product is stored at 0x18c7e, but the tyre error is
     * subtracted from the unrounded product still on the x87 stack. */
    double braked=(1.-in->rear_brake)*v;
    v=(float)braked;
    double displacement=(!rally_physics_before_v10(physics)?braked:v)-lenA;
    const float diff=(float)fabs(displacement);
    double lim=!rally_physics_before_v10(physics)?((double)in->surface_grip*1500.f*in->grip)*(1.+in->rear_brake):
               (1.+in->rear_brake)*in->surface_grip*1500.f*in->grip;
    if (lim >= fabs(displacement)) out->skid = 0;
    else {
        lim=(float)(lim*.5);
        v = (float)(((float)displacement<0 ? -1 : 1) * lim + lenA);
        out->skid = rally_trunc_i32((ld)in->position[0] + in->position[1]) & 0xf;
    }
    double response=(double)dt*5.f*in->drive_share;
    float r=(float)((((double)in->rpm*.6)/in->max_rpm+.7)*response);
    lenA = float_bits(r) < 0x3f800000 ? (float)(((ld)v - lenA) * r + lenA) : v;
    float nB[3];
    A[0] = (float)((ld)s * lenA); A[1] = (float)((ld)y0 * lenA); A[2] = (float)((ld)c * lenA);
    for (int k = 0; k < 3; k++) nB[k] = (float)((ld)B[k] * g);
    if (in->gear != 0) {
        const float m = (float)sqrt((double)((ld)A[1] * A[1] + (ld)A[0] * A[0] + (ld)A[2] * A[2]));
        if (0.0f < m && 1.0L > fabs((ld)rally_physics_difference(physics,ground_angle(nB[0], nB[2]), ground_angle(B[0], B[2])))) {
            float d[3];
            for (int k = 0; k < 3; k++) d[k] = (float)((ld)nB[k] - B[k]);
            /* The two square roots and their ratio stay on the x87 stack
             * until the scaled vector is stored at 0x19241. */
            const double lost = sqrt((double)d[1]*d[1] + (double)d[0]*d[0] + (double)d[2]*d[2]);
            const double forward = sqrt((double)A[1]*A[1] + (double)A[0]*A[0] + (double)A[2]*A[2]);
            const double recovery = in->automatic == 1 ? .3 : ((double)in->rpm/in->max_rpm)*.3+.15;
            double factor = lost*recovery/forward + 1.;
            if(physics==RALLY_PHYSICS_OSR_5_7)factor=(float)((float)lost*recovery/(float)forward+1.);
            for (int k = 0; k < 3; k++) A[k] = (float)((ld)A[k] * factor);
        }
    }
    const float om = (float)(1.0L - in->grounded);
    float W[3];
    for (int k = 0; k < 3; k++) W[k] = (float)((ld)V[k] * om);
    for (int k = 0; k < 3; k++) A[k] = (float)((ld)A[k] + nB[k]);
    for (int k = 0; k < 3; k++) A[k] = (float)((ld)A[k] * in->grounded);
    for (int k = 0; k < 3; k++) A[k] = (float)((ld)A[k] + W[k]);
    if (!(in->accelerator >= (double)0.1) || in->gear == 0) {
        const float len = (float)sqrt((double)((ld)A[1] * A[1] + (ld)A[0] * A[0] + (ld)A[2] * A[2]));
        if (float_bits(len) < 0x43960000) A[0] = A[1] = A[2] = 0.0f;
        else if (float_bits(len) < 0x447a0000) {
            const float f = !(1.0L >= (ld)dt * 2.0f) ? 1.0f : (float)((ld)dt * 2.0f);
            /* 0x194ec..0x1950b leaves 1 - f on the x87 stack and multiplies
             * the three components by it; only the products are stored. */
            const double om2 = rally_physics_before_v13(physics) ? (float)(1.0L - f) : 1.0 - f;
            for (int k = 0; k < 3; k++) A[k] = (float)((ld)A[k] * om2);
        }
    }
    for (uint32_t k = 0; k < 3; k++) {
        const float delta = (float)((ld)A[k] * dt);
        out->position[k] = (float)((ld)in->previous[k] + delta);
    }
    return diff;
}
int rally_tyre_step_versioned(rally_tyre_state *out,const rally_tyre_input *in,rally_physics physics)
{
    if(!out || !in || in->wheel<0 || in->wheel>3 || in->gear<0 || in->gear>4 ||
       in->automatic<0 || in->automatic>1 || !isfinite(in->step) || in->step<0 || in->step>.2f ||
       !isfinite(in->angle) || fabs((double)in->angle)>100 ||
       !isfinite(in->heading) || fabs((double)in->heading)>100 ||
       !isfinite(in->max_rpm) || in->max_rpm<=0)return 0;
    const float values[]={in->wheel_speed,in->front_brake,in->rear_brake,in->accelerator,
       in->side_slip,in->damage,in->wheel_grip,in->surface_grip,in->grip,in->drive_share,
       in->rpm,in->grounded,in->reverse_easing};
    for(unsigned j=0;j<sizeof values/sizeof *values;j++)if(!isfinite(values[j]) || fabs((double)values[j])>1000000)return 0;
    for(int k=0;k<3;k++)if(!isfinite(in->velocity[k]) || !isfinite(in->normal[k]) ||
       !isfinite(in->position[k]) || !isfinite(in->previous[k]))return 0;
    rally_tyre_state result={0};result.error=tyre_math(&result,in,physics);
    for(int k=0;k<3;k++)if(!isfinite(result.position[k]))return 0;
    if(!isfinite(result.error))return 0;
    *out=result;return 1;
}

int rally_tyre_step(rally_tyre_state *out,const rally_tyre_input *in)
{
    return rally_tyre_step_versioned(out,in,0);
}

/* Body geometry/motion adapted from existing hand-written fork equations. */
static void turn_vector(float v[3], float roll, float pitch, float turn)
{
    double s=sin((double)roll),c=cos((double)roll);
    float x = (float)((double)v[0] * c - (double)v[1] * s), y = (float)((double)v[1] * c + (double)v[0] * s);
    v[0] = x; v[1] = y;
    s=sin((double)pitch);c=cos((double)pitch);
    y = (float)((double)v[1] * c + (double)v[2] * s);
    float z = (float)((double)v[2] * c - (double)v[1] * s);
    v[1] = y; v[2] = z;
    s=sin((double)turn);c=cos((double)turn);
    x = (float)((double)v[0] * c - (double)v[2] * s);
    z = (float)((double)v[2] * c + (double)v[0] * s);
    v[0] = x; v[2] = z;
}
static void hold_body_angle(float *angle,float easing)
{
    double sign=*angle<0?-1.:1.;
    if(fabs((double)*angle)>1.413716733455658)
        *angle=(float)(sign*3.14159274f*.45);
    if(fabs((double)*angle)>.942477822303772){
        float target=(float)(sign*3.14159274f*.3);
        *angle=rally_angle_ease(*angle,target,easing);
    }
}
static int body_corners_kernel(rally_body *b)
{
    float ahead[3] = { 0.0f, 0.0f, -1.0f }, side[3] = { -1.0f, 0.0f, 0.0f };
    turn_vector(ahead, -b->angle[2], b->angle[0], b->angle[1]);
    const float half = (float)((double)b->length * (double)0.5);
    for (int k = 0; k < 3; k++) ahead[k] = (float)((double)ahead[k] * half);
    turn_vector(side, -b->angle[2], b->angle[0], b->angle[1]);
    const float width = (float)((double)b->width * (double)0.5);
    for (int k = 0; k < 3; k++) side[k] = (float)((double)side[k] * width);
    static const int at[4]={2,0,3,1};
    static const int sa[4] = { 1, 1, -1, -1 }, ss[4] = { 1, -1, 1, -1 };
    for (int i = 0; i < 4; i++) {
        float *o=b->corner[at[i]];
        o[0]     = (float)(((double)b->position[0] + sa[i] * (double)ahead[0]) + ss[i] * (double)side[0]);
        o[2] = (float)(((double)b->position[2] + sa[i] * (double)ahead[2]) + ss[i] * (double)side[2]);
        o[1] = (float)(((double)b->position[1] + sa[i] * (double)ahead[1]) + ss[i] * (double)side[1]);
    }
    return 1;
}
static int body_angles_kernel(rally_body *b,float angle_easing,int legacy_math)
{
    float previous_roll=b->angle[2];
    typedef double ld;
    float A[3], B[3];
    for (uint32_t k = 0; k < 3; k++) {
        /* 0x1a658 spills the first difference. The opposite side stays
         * on the x87 stack through the sum and the half-length scale. */
        const float left = b->corner[0][k] - b->corner[1][k];
        const double right = (double)b->corner[2][k] - b->corner[3][k];
        A[k] = legacy_math ? ((float)right + left)*.5f : (float)((right + left)*.5);
    }
    for (uint32_t k = 0; k < 3; k++) {
        const float back = b->corner[3][k] - b->corner[1][k];
        const double front = (double)b->corner[2][k] - b->corner[0][k];
        B[k] = legacy_math ? ((float)front + back)*.5f : (float)((front + back)*.5);
    }
    b->angle[1] = ground_angle(A[0], A[2]);
    float a = -b->angle[1];
    double sn=sin((ld)a),cs=cos((ld)a);
    const float az = (float)((ld)A[2] * cs + (ld)A[0] * sn);
    b->angle[0] = ground_angle(A[1], az);
    a = -b->angle[1];
    sn=sin((ld)a);cs=cos((ld)a);
    const float bx = (float)((ld)B[0] * cs - (ld)B[2] * sn), bz = (float)((ld)B[2] * cs + (ld)B[0] * sn);
    a = -b->angle[0];
    sn=sin((ld)a);cs=cos((ld)a);
    const float by = (float)((ld)B[1] * cs + (ld)bz * sn);
    b->angle[2] = -ground_angle(by, bx);
    b->angle[0] = (float)rally_angle_difference(b->angle[0], 0.0f);
    b->angle[1] = (float)rally_angle_difference(b->angle[1], 0.0f);
    b->angle[2] = (float)rally_angle_difference(b->angle[2], 0.0f);
    hold_body_angle(&b->angle[0],angle_easing);
    hold_body_angle(&b->angle[2],angle_easing);
    /* Only the roll is renormalized after the easing call at 0x1ae0f. */
    b->angle[2]=(float)rally_angle_difference(b->angle[2],0);
    double roll_delta=(double)b->angle[2]-previous_roll;
    if(roll_delta>.4)b->angle[2]=(float)((double)previous_roll+.2);
    else if(roll_delta<-.4)b->angle[2]=(float)((double)previous_roll-.2);
    float m[3];
    for (uint32_t k = 0; k < 3; k++)
        m[k] = (float)((float)((float)((float)((ld)b->corner[2][k] + b->corner[0][k]) + (ld)b->corner[3][k]) + (ld)b->corner[1][k]) * 0.25f);
    b->position[0] = rally_trunc_i32(m[0]);
    b->position[2] = rally_trunc_i32(m[2]);
    for (uint32_t i = 0; i < 4; i++) b->corner[i][1] = (float)b->wheel_height[i];
    b->ground_roll = (float)atan((ld)(float)(b->ground_height[0] - b->ground_height[2]) / b->width);
    b->ground_pitch = (float)atan((ld)(float)(b->ground_height[2] - b->ground_height[3]) / b->length);    return 1;
}
static int body_motion_kernel(rally_body *b,float step,rally_physics physics)
{
    int legacy_math=rally_physics_before_v10(physics);
    const int rounded_length=!rally_physics_before_v12(physics);
    typedef double ld;
    const float dx = (float)rally_sub_i32(b->position[0],b->previous_position[0]);
    const float dz = (float)rally_sub_i32(b->position[2],b->previous_position[2]);
    const float dy = (float)rally_sub_i32(b->position[1],b->previous_position[1]);
    if (float_zero(dx) && float_zero(dz)) b->direction = b->angle[1];
    else b->direction = ground_angle(dx, dz);
    const float dt=step;
    if (float_zero(dt)) b->speed = 0;
    else {
        /* STARTL 0x1b835 keeps the square root on the x87 stack and
         * multiplies by the single-precision reciprocal at 0x110640. */
        const double len = sqrt((ld)dy * dy + (ld)dx * dx + (ld)dz * dz);
        b->speed = (float)(len / dt * 3600.0 * 0.0000025f);
    }
    float best[3] = { 0.0f, 0.0f, 0.0f };
    for (uint32_t i = 0; i < 4; i++) {
        float *push=b->velocity[i],*corner=b->corner[i],*was=b->previous_corner[i];
        if (float_zero(dt)) { push[2] = 0; push[1] = push[2]; push[0] = push[1]; continue; }
        /* 0x1bca3..0x1bcf4 scales X/Y in registers, then reloads Z. */
        double inverse_step=1./dt;
        for (uint32_t k = 0; k < 3; k++) {
            double displacement=(double)corner[k]-was[k];
            if (legacy_math) push[k]=(float)((float)displacement/(double)dt);
            else push[k]=(float)((k==2?(float)displacement:displacement)*inverse_step);
        }
        if (!(0.0f >= b->correction_time)) {
            float *k7=b->previous_velocity[i];
            /* 0x1bd62..0x1bd98 stores the squares of Y and Z as floats, not that of X. */
            const float own = rounded_length
                ? (float)sqrt((ld)k7[0] * k7[0] + (float)((ld)k7[1] * k7[1]) + (float)((ld)k7[2] * k7[2]))
                : (float)sqrt((double)((ld)k7[1] * k7[1] + (ld)k7[0] * k7[0] + (ld)k7[2] * k7[2]));
            const float cap = own > 3330.0f ? own : 3330.0f;
            /* 0x1b917 compares the unrounded length; 0x1b94c stores it for the division. */
            const double length = sqrt((double)((ld)push[1] * push[1] + (ld)push[0] * push[0] + (ld)push[2] * push[2]));
            const float m = (float)length;
            if ((rounded_length ? length : (double)m) > cap) {
                float u[3] = { 0.0f, 0.0f, 0.0f };
                if (!float_zero(m)) { const float inv = (float)(1.0L / m); for (uint32_t k = 0; k < 3; k++) u[k] = (float)((ld)push[k] * inv); }
                for (uint32_t k = 0; k < 3; k++) push[k] = (float)((ld)u[k] * cap);
                const float old[3] = { corner[0], corner[1], corner[2] };
                for (uint32_t k = 0; k < 3; k++) corner[k] = (float)((ld)was[k] + (float)((ld)push[k] * dt));
                float d[3];
                for (uint32_t k = 0; k < 3; k++) d[k] = (float)((ld)corner[k] - old[k]);
                /* 0x1bb3f squares Y before its store; 0x1bbda stores only the new length. */
                const double dy_exact = rounded_length ? (ld)corner[1] - old[1] : d[1];
                const float dl = (float)sqrt((double)(dy_exact * d[1] + (ld)d[0] * d[0] + (ld)d[2] * d[2]));
                const double bl = sqrt((double)((ld)best[1] * best[1] + (ld)best[0] * best[0] + (ld)best[2] * best[2]));
                if ((rounded_length ? bl : (double)(float)bl) < dl) { best[0] = d[0]; best[1] = d[1]; best[2] = d[2]; }
            }
        }
    }
    b->correction_time = 0;
    b->position[0] = rally_trunc_i32((ld)b->position[0] + best[0]);
    b->position[2] = rally_trunc_i32((ld)b->position[2] + best[2]);
    const float h = (float)-sqrt((double)((ld)dz * dz + (ld)dx * dx));
    if (float_zero(h)) b->slope = 0;
    else b->slope = ground_angle(dy, h);
    if (float_zero(dt)) b->turn_rate = 0;
    else b->turn_rate = (float)((ld)rally_physics_difference(physics,b->angle[1], b->previous_heading) / dt);
    b->slip = (float)rally_physics_difference(physics,b->direction, b->angle[1]);    return 1;
}
/* Track-wall correction, written against the fork's existing wall equations;
 * scene sampling and effect emission stay outside the numerical stage. */
static void rotate_integer(int x,int z,float a,int *rx,int *rz)
{
    double c=cos((double)a),s=sin((double)a);
    *rx=rally_trunc_i32((double)z*s+(double)x*c);
    *rz=rally_trunc_i32((double)z*c-(double)x*s);
}
/* 0x22376 compares the signed, wrapped sum of two absolute distances. */
static int32_t wall_distance(int32_t x,int32_t z)
{
    uint32_t ax=x<0?0u-(uint32_t)x:(uint32_t)x;
    uint32_t az=z<0?0u-(uint32_t)z:(uint32_t)z;
    return (int32_t)(ax+az);
}
static int wall_step_kernel(rally_wall_state *state,rally_body *body,
                    const rally_wall_sample walls[4],const rally_wall_input *in,rally_physics physics)
{
    if(!state || !body || !walls || !in || !isfinite(in->top_speed) || in->top_speed<=0)return 0;
    rally_wall_state s=*state;rally_body b=*body;
    s.effect=(rally_wall_effect){0};s.touching=0;s.move_x=s.move_y=0;s.impact=0;s.damage_share=0;s.damage_side=-1;
    int last=-1;
    float *angles=s.wheel_angle;int *dx=s.wheel_move_x,*dz=s.wheel_move_z;
    if(!(walls[0].outside || walls[1].outside || walls[2].outside || walls[3].outside)){*state=s;return 1;}
    for(int i=0;i<4;i++) {
        if(!walls[i].outside){dx[i]=dz[i]=0;angles[i]=0;continue;}
        last=i;s.touching=1;
        /* 0x221e0 leaves a missed outside wheel's previous correction
         * intact. The final direction check uses the last wall record. */
        if(!walls[i].valid)continue;
        int x=rally_sub_i32(rally_trunc_i32(b.corner[i][0]),walls[i].x);
        int z=rally_sub_i32(rally_trunc_i32(b.corner[i][2]),walls[i].y),rx,rz;
        angles[i]=(float)rally_physics_difference(physics,3.14159274f,walls[i].angle);
        rotate_integer(x,z,angles[i],&rx,&rz);rx=2;
        rotate_integer(rx,rz,-angles[i],&rx,&rz);
        dx[i]=rally_sub_i32(rx,x);dz[i]=rally_sub_i32(rz,z);
    }
    for(int i=0;i<4;i++)if(walls[i].outside && wall_distance(s.move_x,s.move_y)<=wall_distance(dx[i],dz[i])) {
        s.move_x=dx[i];s.move_y=dz[i];s.angle=angles[i];s.wheel=i;
    }
    for(int i=0;i<4;i++)if(!walls[i].outside) {
        float wx=(float)((double)walls[last].x-b.corner[i][0]),wz=(float)((double)walls[last].y-b.corner[i][2]);
        if(fabs(rally_physics_difference(physics,ground_angle((float)s.move_x,(float)s.move_y),ground_angle(wx,wz)))<1.570796370506286){s.touching=0;*state=s;return 1;}
        break;
    }
    s.effect.emitted=1;memcpy(s.effect.point,b.corner[s.wheel],sizeof s.effect.point);memcpy(s.effect.velocity,b.velocity[s.wheel],sizeof s.effect.velocity);s.effect.velocity[0]=0;
    s.effect.impulse=(float)((double)in->speed*400000.f*.00027777778450399637f);
    b.position[0]=(int32_t)((uint32_t)b.position[0]+(uint32_t)s.move_x);
    b.position[2]=(int32_t)((uint32_t)b.position[2]+(uint32_t)s.move_y);
    if(fabs(rally_physics_difference(physics,s.angle,b.angle[1]))>1.570796370506286)s.angle=(float)rally_physics_difference(physics,s.angle,3.14159274f);
    double heading=b.angle[1];
    float px=(float)b.position[0],pz=(float)b.position[2];
    float vx=(float)sin(heading),vz=(float)-cos(heading);
    float wx=(float)walls[last].x,wz=(float)walls[last].y;
    float ex=(float)sin((double)s.angle),ez=(float)-cos((double)s.angle);
    if((fabs((double)in->slip)*in->speed)/in->top_speed<.6283185482025146) {
        float denominator=(float)((double)ez*vx-(double)vz*ex);
        if(denominator==0) {
            s.spin_target=s.angle;s.spin=rally_physics_difference(physics,s.spin_target,b.angle[1])<0?-1:1;
        } else {
            float forward=(float)((((double)pz-wz)*ex+((double)wx-px)*ez)/denominator);
            if(forward>0) {
                float target=s.angle;
                /* 0x2273d: below 30 a computer driver always turns back along the road. */
                if(in->ai_driver && in->speed<30.f && !rally_physics_before_v12(physics)) {
                    if(fabs(rally_physics_difference(physics,s.angle,in->road_heading))>1.570796370506286)
                        target=(float)rally_physics_difference(physics,s.angle,3.14159274f);
                } else if(in->speed<20.f && fabs((double)in->requested_steer)>in->max_steer*.2) {
                    int sign=in->requested_steer<0?-1:1;
                    float off=(float)rally_physics_difference(physics,(float)((double)sign*1.57079637f+b.angle[1]),s.angle);
                    if(fabs((double)off)>1.570796370506286)target=(float)rally_physics_difference(physics,s.angle,-3.14159274f);
                } else if((1.57079637-fabs(rally_physics_difference(physics,b.angle[1],in->road_heading)))*in->right_way<0 &&
                          fabs(rally_physics_difference(physics,in->road_heading,s.angle))>1.570796370506286)
                    target=(float)rally_physics_difference(physics,s.angle,-3.14159274f);
                s.spin=rally_physics_difference(physics,target,b.angle[1])<0?-1:1;
                s.spin_target=(float)((double)s.spin*3.14159274f*.06+target);
            }
            float side=(float)rally_physics_difference(physics,(float)((double)ground_angle((float)s.move_x,(float)s.move_y)+3.14159274f),b.angle[1]);
            double across=fabs(sin(rally_physics_difference(physics,ground_angle(b.velocity[s.wheel][0],b.velocity[s.wheel][2]),s.angle)));
            float *push=b.velocity[s.wheel];
            /* 0x229e5 multiplies the unrounded length; the share uses the stored reciprocal of pi/4. */
            const int legacy=rally_physics_before_v12(physics);
            double magnitude=sqrt((double)push[1]*push[1]+(double)push[0]*push[0]+(double)push[2]*push[2]);
            s.impact=(float)((legacy?(double)(float)magnitude:magnitude)*across);
            double share;
            if(fabs((double)side)<.7853981852531433){s.damage_side=1;share=fabs((double)side);}
            else if(fabs((double)side)>2.35619455575943){s.damage_side=3;share=fabs((double)3.14159274f-side);}
            else if(side<0){s.damage_side=0;share=fabs(-(double)side-1.57079637f);}
            else {s.damage_side=2;share=fabs((double)side-1.57079637f);}
            s.damage_share=(float)(legacy?share/.7853981852531433:share*1.2732395093040456);
        }
    }
    double into=-cos((double)b.direction)*s.move_y+sin((double)b.direction)*s.move_x;
    if(into<=0) {
        float mean=(float)((((double)s.vertical_speed[0]+s.vertical_speed[1])+s.vertical_speed[2]+s.vertical_speed[3])*.25);
        for(int i=0;i<4;i++)s.vertical_speed[i]=mean;
    } else s.touching=0;
    b.correction_time=.3f;*body=b;*state=s;return 1;
}

int rally_damage_apply(rally_damage *state,int side,int wheel,float share,
                        float impact,float multiplier)
{
 if(!state || side<0 || side>3 || wheel<0 || wheel>3 || !isfinite(share) || share<0 || share>9 ||
    !isfinite(impact) || impact<0 || !isfinite(multiplier) || multiplier<0 || multiplier>100)return 0;
 rally_damage s=*state;
 if(!isfinite(s.engine) || s.engine<0 || s.engine>2)return 0;
 for(int i=0;i<4;i++)if(!isfinite(s.wheel[i]) || s.wheel[i]<0 || s.wheel[i]>2 || !isfinite(s.body[i]) || s.body[i]>1)return 0;
 s.body[side]=(float)((1.-share)*impact*(double).00005f+s.body[side]);
 if(s.body[side]>=1) {
  s.body[side]=1;
  if(impact>2000.f){static const unsigned flags[4]={0x2000,0x0800,0x4000,0x1000};s.look|=flags[side];}
 }
 float force=(float)((double)impact*multiplier);
 if(!isfinite(force))return 0;
 s.wheel[wheel]=(float)((double)share*force*(double).00002f+s.wheel[wheel]);
 if(s.wheel[wheel]>2)s.wheel[wheel]=2;
 if(wheel==0 || wheel==2)s.engine=(float)((double)share*force*(double).00001f+s.engine);
 if(side==1)s.engine=(float)((1.-share)*force*(double).00001f+s.engine);
 if(s.engine>2)s.engine=2;
 s.spring_rate[wheel]=(int)((1.-s.wheel[wheel])*55.f+(double)s.wheel[wheel]*99.f);
 *state=s;return 1;
}

static int body_valid(const rally_body *b)
{
 if(!b || b->width<1 || b->length<1 || b->width>10000 || b->length>10000)return 0;
 for(int k=0;k<3;k++) {
  if(!isfinite(b->angle[k]) || fabs((double)b->angle[k])>100)return 0;
  for(int i=0;i<4;i++) {
   float v[]={b->corner[i][k],b->previous_corner[i][k],b->velocity[i][k],b->previous_velocity[i][k]};
   for(int j=0;j<4;j++)if(!isfinite(v[j]))return 0;
  }
 }
 for(int i=0;i<4;i++)if(b->ground_height[i]< -10000000 || b->ground_height[i]>10000000)return 0;
 if(!isfinite(b->speed))return 0;
 float scalar[]={b->previous_heading,b->direction,b->slope,b->turn_rate,b->slip,b->correction_time,b->ground_roll,b->ground_pitch};
 for(unsigned i=0;i<sizeof scalar/sizeof *scalar;i++)if(!isfinite(scalar[i]) || fabs((double)scalar[i])>10000000)return 0;
 return 1;
}
int rally_body_corners(rally_body *body)
{
 if(!body_valid(body))return 0;rally_body b=*body;body_corners_kernel(&b);if(!body_valid(&b))return 0;*body=b;return 1;
}
int rally_body_angles_versioned(rally_body *body,float coefficient,int legacy_math)
{
 if(!body_valid(body) || !isfinite(coefficient) || coefficient<0 || coefficient>1)return 0;
 rally_body b=*body;body_angles_kernel(&b,coefficient,legacy_math);if(!body_valid(&b))return 0;*body=b;return 1;
}
int rally_body_angles(rally_body *body,float coefficient)
{
 return rally_body_angles_versioned(body,coefficient,0);
}
int rally_body_motion_physics(rally_body *body,float step,rally_physics physics)
{
 if(!body_valid(body) || !isfinite(step) || step<0 || step>.2f)return 0;
 rally_body b=*body;body_motion_kernel(&b,step,physics);if(!body_valid(&b))return 0;*body=b;return 1;
}
int rally_body_motion_versioned(rally_body *body,float step,int legacy_math)
{
 return rally_body_motion_physics(body,step,legacy_math?RALLY_PHYSICS_OSR_8_9:RALLY_PHYSICS_DOS);
}
int rally_body_motion(rally_body *body,float step)
{
 return rally_body_motion_versioned(body,step,0);
}
int rally_wall_step_versioned(rally_wall_state *state,rally_body *body,const rally_wall_sample walls[4],const rally_wall_input *input,rally_physics physics)
{
 if(!state || !body_valid(body) || !walls || !input || state->spin< -1 || state->spin>1 || !isfinite(state->spin_target) || fabs((double)state->spin_target)>100)return 0;
 if(!isfinite(input->speed))return 0;
 float scalars[]={input->top_speed,input->slip,input->requested_steer,input->max_steer,input->road_heading,input->right_way};
 for(unsigned i=0;i<sizeof scalars/sizeof *scalars;i++)if(!isfinite(scalars[i]) || fabs((double)scalars[i])>1000000)return 0;
 for(int i=0;i<4;i++)if(!isfinite(state->vertical_speed[i]) || walls[i].x< -10000000 || walls[i].x>10000000 || walls[i].y< -10000000 || walls[i].y>10000000 || !isfinite(walls[i].angle) || fabs((double)walls[i].angle)>100)return 0;
 return wall_step_kernel(state,body,walls,input,physics);
}

int rally_wall_step(rally_wall_state *state,rally_body *body,const rally_wall_sample walls[4],const rally_wall_input *input)
{
 return rally_wall_step_versioned(state,body,walls,input,RALLY_PHYSICS_DOS);
}
