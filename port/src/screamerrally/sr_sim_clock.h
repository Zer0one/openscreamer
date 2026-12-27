#ifndef OS_RALLY_CLOCK_H
#define OS_RALLY_CLOCK_H

/* STARTL 0x3e4d0. The caller supplies elapsed 100 Hz counter ticks after
 * at least one tick has arrived. Filtering precedes the elapsed-time cap. */
typedef struct { float step,elapsed; } sr_clock_sample;

/* How many ticks the port waits for before a frame of the race or of the menu.  STARTL waits for
 * one (0x400a4), and the step is never under 0.02 s: a machine that draws more than fifty
 * pictures a second runs the original faster than its makers saw it, 1.2 times the clock at
 * sixty a second and twice at a hundred, where a machine of its day gave 1.1 in the race and
 * 1 in the menu.  The port waits for two, as Screamer and Screamer 2 do (0x1fc30, 0x4cd24):
 * fifty frames a second at most, on any screen.  The port's own (25 December 2026).
 * With Frame Rate at 60 it waits for one, as the original (27 December 2026): the host shows sixty
 * pictures a second at most, and the step stands at its least.
 * The first frame after a clock is set waits for one, as it always did: under fifty pictures a
 * second, where no later frame comes sooner than two ticks after the last, nothing changes. */
enum { SR_CLOCK_WAIT=2 };
static inline unsigned sr_clock_wait(int first,int past_fifty) { return first || past_fifty?1:SR_CLOCK_WAIT; }

static inline sr_clock_sample sr_race_clock(float previous,unsigned ticks)
{
    float elapsed=(float)(.01*ticks);
    float step=(float)((9.*previous+1.1*elapsed)/10.);
    if(step>2.f*previous)step=2.f*previous;
    if(step<.02f)step=.02f;
    if(step>.2f)step=.2f;
    return (sr_clock_sample){step,elapsed>.3f?.3f:elapsed};
}
/* 0x24320 publishes a fractional pose once per replay presentation. */
static inline float sr_replay_fraction(float target,float consumed,float elapsed)
{
    if(target>consumed || elapsed<=0.f)return 1.f;
    return (float)(((double)target-((double)consumed-elapsed))/elapsed);
}
/* STARTL 0x3e5ea. The animated mesh phase belongs to the rendering
 * timeline, including when one display update consumes several replay inputs. */
static inline float sr_mesh_phase(float previous,float step)
{
    float phase=(float)((double)previous+.3*(double)step);
    return phase>=1.f?phase-1.f:phase;
}
#endif
