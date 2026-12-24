/* Test-only typed fixture adapter. */
#include "rally_reference_bridge.c"
#include "screamerrally/sr_sim_ai.h"
int ai_fixture(void*p,const sr_ai_input*in,const float*v,sr_ai_output*out,unsigned char*record)
{
 sr_drive*r=p;r->body.speed=v[0];r->body.direction=v[1];r->body.angle[1]=v[2];r->body.turn_rate=v[3];r->body.slip=v[4];r->engine.rear_brake=v[5];r->suspension.grounded=v[6];
 r->tuning.spec.drive_share[2]=v[7];r->tuning.spec.drive_share[3]=v[8];
 for(int k=0;k<3;k++)r->body.position[k]=(int)v[9+k];
 export_record(p,record);return sr_ai_step(out,r,in);
}
int traffic_fixture(void*p,const sr_ai_input*in,const float*v,sr_ai_output*out,unsigned char*record,sr_ai_vehicle*traffic,int count)
{
 if(!ai_fixture(p,in,v,out,record))return 0;
 sr_drive*r=p;
 for(int i=0;i<SR_SURFACES;i++)for(int j=0;j<3;j++)r->track.surface[i].grip[j]=1;
 return sr_ai_traffic_step(out,r,in,traffic,count);
}
