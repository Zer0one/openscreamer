#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <locale.h>
#include <stdio.h>
#include <string.h>
#include "screamerrally/sr_sim_car.h"

int main(void)
{
    /* Synthetic input, never original game data. Invalid content must not
     * partially overwrite a live instance or let the gearbox index past 4. */
    const char row[]="CAR_PARAMS\r\n* comment\r\n"
        "f150 f9000 d1 d4 f1 f1 f.9 f1 f1 f1 f1 f.5 f.5 f.5 f.5 f.5 f.25 "
        "d40 d30 d30 d-10 d550\r\nEND_LIST";
    rally_car_spec specs[RALLY_CAR_SPECS];memset(specs,0xa5,sizeof specs);
    assert(rally_car_specs_read(row,sizeof row-1,specs)==1);
    assert(specs[0].gears==4 && specs[0].camera_back==-10);
    /* The component must read game decimals even inside a localized frontend,
     * without replacing that frontend's locale. The macOS fixture is available
     * locally; other hosts can omit this optional installed locale. */
    if(setlocale(LC_NUMERIC,"it_IT.UTF-8")) {
        assert(rally_car_specs_read(row,sizeof row-1,specs)==1);
        assert(specs[0].grip==.9f);
        assert(strchr(localeconv()->decimal_point,','));
        setlocale(LC_NUMERIC,"C");
    }
    rally_car_spec before[RALLY_CAR_SPECS];memcpy(before,specs,sizeof before);
    assert(!rally_car_specs_read(row,sizeof row-9,specs));
    assert(!memcmp(before,specs,sizeof before));
    char bad[sizeof row];memcpy(bad,row,sizeof row);
    memcpy(strstr(bad,"f150"),"fnan",4);
    assert(!rally_car_specs_read(bad,sizeof bad-1,specs));
    memcpy(bad,row,sizeof row);strstr(bad,"d4")[1]='5';
    assert(!rally_car_specs_read(bad,sizeof bad-1,specs));
    assert(!memcmp(before,specs,sizeof before));

    rally_car_setup setup={2,2,-1,2,2,2};const int preferred[3]={0,2,4};
    rally_car_tuning a,b;
    assert(rally_car_tune(&a,specs,&setup,0,preferred,0));
    assert(rally_car_tune(&b,specs,&setup,0,preferred,1));
    assert(a.tyre==1 && a.spec.max_steer>b.spec.max_steer);
    assert(!memcmp(before,specs,sizeof before));assert(setup.tyre==-1);
    rally_car_tuning saved=a;setup.tyre=3;
    assert(!rally_car_tune(&a,specs,&setup,0,preferred,0));
    assert(!memcmp(&a,&saved,sizeof a));

    rally_powertrain one={0},two={0};
    rally_car_input gas={1,0,0,0},brake={0,1,0,0};
    rally_engine_feedback feedback={0,0,1,0,1,0,0};
    assert(rally_car_pedals(&one,&a,&gas));
    assert(rally_engine_step(&one,&a,&feedback,&gas,.04f,.04f,0));
    assert(one.gear==0);               /* the start flag owns the gearbox */
    assert(rally_engine_step(&one,&a,&feedback,&gas,.04f,.04f,1));
    assert(one.gear==1 && one.rpm>0);
    assert(!two.gear && !two.rpm);     /* instances share no mutable state */
    assert(rally_car_pedals(&two,&a,&brake));
    assert(two.front_brake+two.rear_brake==1);
    rally_powertrain keep=one;feedback.speed=NAN;
    assert(!rally_engine_step(&one,&a,&feedback,&gas,.04f,.04f,1));
    assert(!memcmp(&one,&keep,sizeof one));
    gas.accelerator=INFINITY;assert(!rally_car_pedals(&one,&a,&gas));
    assert(!memcmp(&one,&keep,sizeof one));
    feedback.speed=20;
    rally_steering steer={.3f,.4f};
    rally_steering_input input={1,.8f,.5f,RALLY_STEER_AXIS,1};
    assert(rally_steering_step(&steer,&one,&a,&feedback,&input));
    assert(!steer.angle && !steer.requested && !one.accelerator && !one.front_brake && one.rear_brake==1);
    rally_steering steer_keep=steer;input.travel=0;keep=one;
    assert(!rally_steering_step(&steer,&one,&a,&feedback,&input));
    assert(!memcmp(&steer,&steer_keep,sizeof steer) && !memcmp(&one,&keep,sizeof one));
    rally_wheel_position positions[4]={{-1,0,-1},{-1,0,1},{1,0,-1},{1,0,1}};
    rally_ground_sample ground[4]={{1,10,3,{0,100,0}},{0},{0},{0}};
    rally_wheel_contact contact[4]={{0}};
    contact[3].kind=77;contact[3].normal[1]=42;
    assert(rally_wheel_contacts(contact,positions,ground));
    for(int i=0;i<4;i++)assert(contact[i].touching && contact[i].height==10);
    assert(contact[3].kind==77 && contact[3].normal[1]==42);
    ground[1]=ground[2]=ground[0];positions[2]=positions[1];
    rally_wheel_contact previous[4];memcpy(previous,contact,sizeof previous);
    assert(!rally_wheel_contacts(contact,positions,ground));
    assert(!memcmp(previous,contact,sizeof previous));
    rally_suspension suspension={0},saved_suspension=suspension;
    rally_suspension_input spring_input={0};spring_input.top_speed=150;spring_input.step=.04f;
    for(int i=0;i<4;i++){suspension.wheel[i].rest=30;suspension.wheel[i].travel=30;}
    assert(rally_suspension_step(&suspension,contact,&spring_input));
    saved_suspension=suspension;spring_input.step=NAN;
    assert(!rally_suspension_step(&suspension,contact,&spring_input));
    assert(!memcmp(&suspension,&saved_suspension,sizeof suspension));
    puts("PASS Rally bounds, setup/state isolation, controls, inferred contacts and degenerate-ground rejection");
    return 0;
}
