#include "screamerrally/sr_sim_sparks.h"
#include "screamerrally/sr_sim_random.h"
#include "screamerrally/sr_sim_car.h"
#include <math.h>
#include <string.h>
int rally_sparks_emit_state(rally_spark*out,const float point[3],const float velocity[3],float impulse,int group,uint32_t seed,uint32_t *state)
{
 if(!state || !out || !point || !velocity || !isfinite(impulse) || impulse<0 || (group!=0 && group!=1))return 0;
 for(int k=0;k<3;k++)if(!isfinite(point[k]) || !isfinite(velocity[k]))return 0;
 double amount=(double)impulse*3600.f*2.499999936844688e-6f*30.f*.01666666753590107f;
 int count=amount>30?30:(int)amount;
 for(int i=0;i<count;i++) {
  rally_spark*p=out+(group?i:i+30);p->life=2;memcpy(p->position,point,sizeof p->position);p->position[1]=(float)((double)p->position[1]+100.);
  p->velocity[0]=(float)((double)(rally_random_next(&seed)%3000)+(double)velocity[0]*.9-1500.);
  p->velocity[2]=(float)((double)(rally_random_next(&seed)%3000)+(double)velocity[2]*.9-1500.);
  p->velocity[1]=(float)(rally_random_next(&seed)%2000+1000);
  p->angle[0]=(float)((double)(rally_random_next(&seed)%500)*.012566370889544487f);
  p->angle[2]=(float)((double)(rally_random_next(&seed)%500)*.012566370889544487f);
  p->angle[1]=(float)((double)(rally_random_next(&seed)%500)*.012566370889544487f);p->active=1;
 }
 *state=seed;
 return 1;
}
int rally_sparks_emit(rally_spark*out,const float point[3],const float velocity[3],float impulse,int group,uint32_t seed)
{
 return rally_sparks_emit_state(out,point,velocity,impulse,group,seed,&seed);
}
void rally_spark_pose(const rally_spark *spark,int position[3],int angle[3])
{
 for(int k=0;k<3;k++){
  position[k]=rally_trunc_i32(spark->position[k]);
  angle[k]=rally_trunc_i32((double)spark->angle[k]*1024.f*.31830987334251404f)&0x7ff;
 }
}
int rally_sparks_step(rally_spark*out,float step,float elapsed)
{
 if(!out || !isfinite(step) || step<0 || step>1 || !isfinite(elapsed) || elapsed<0 || elapsed>1)return 0;
 rally_spark next[RALLY_SPARKS];memcpy(next,out,sizeof next);
 for(int i=0;i<RALLY_SPARKS;i++)if(next[i].active) {
  rally_spark*p=next+i;double vertical=(double)p->velocity[1]-(double)step*7848.;p->velocity[1]=(float)vertical;
  for(int k=0;k<3;k++)p->position[k]=(float)((double)p->velocity[k]*step+p->position[k]);
  p->angle[0]=(float)((double)p->angle[0]-(double)p->velocity[0]*step*.0008);
  p->angle[1]=(float)((double)p->angle[1]-vertical*step*.0004);
  p->angle[2]=(float)((double)p->angle[2]-(double)p->velocity[2]*step*.00015);
  p->life=(float)((double)p->life-elapsed);if(p->life<=0)p->active=0;
  if(!isfinite(p->life))return 0;for(int k=0;k<3;k++)if(!isfinite(p->position[k]) || !isfinite(p->angle[k]) || !isfinite(p->velocity[k]))return 0;
 }
 memcpy(out,next,sizeof next);return 1;
}
