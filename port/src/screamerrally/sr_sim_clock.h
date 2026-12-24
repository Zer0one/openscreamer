#ifndef OS_RALLY_CLOCK_H
#define OS_RALLY_CLOCK_H

/* STARTL 0x3e4d0. The caller supplies elapsed 100 Hz counter ticks after
 * at least one tick has arrived. Filtering precedes the elapsed-time cap. */
typedef struct { float step,elapsed; } rally_clock_sample;

static inline rally_clock_sample rally_race_clock(float previous,unsigned ticks)
{
    float elapsed=(float)(.01*ticks);
    float step=(float)((9.*previous+1.1*elapsed)/10.);
    if(step>2.f*previous)step=2.f*previous;
    if(step<.02f)step=.02f;
    if(step>.2f)step=.2f;
    return (rally_clock_sample){step,elapsed>.3f?.3f:elapsed};
}
/* 0x24320 publishes a fractional pose once per replay presentation. */
static inline float rally_replay_fraction(float target,float consumed,float elapsed)
{
    if(target>consumed || elapsed<=0.f)return 1.f;
    return (float)(((double)target-((double)consumed-elapsed))/elapsed);
}
/* STARTL 0x3e5ea. The animated mesh phase belongs to the rendering
 * timeline, including when one display update consumes several replay inputs. */
static inline float rally_mesh_phase(float previous,float step)
{
    float phase=(float)((double)previous+.3*(double)step);
    return phase>=1.f?phase-1.f:phase;
}
#endif
