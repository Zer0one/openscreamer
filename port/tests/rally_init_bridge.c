/* Private adapter for the original initializer's numeric tail. */
#include "rally_reference_bridge.c"
int init_fixture(void*p,int x,int z,float heading,unsigned char*prepared,unsigned char*after)
{
 rally_drive*base=p,r;
 if(!rally_drive_init(&r,&base->tuning,&base->track,&base->model,&world,x,z,heading))return 0;
 export_record(&r,after);memcpy(prepared,after,0xcc8);
 int sentinel=-100000;memcpy(prepared+0x4dc,&sentinel,4);float zero=0;memcpy(prepared+0x2c,&zero,4);
 for(int w=0;w<4;w++){
  int off=0x574+w*0x70,yes=1;float rest=(float)r.tuning.spec.ride_height,travel=(float)r.tuning.spec.extension;
  memcpy(prepared+off,&zero,4);memcpy(prepared+off+0x14,&rest,4);memcpy(prepared+off+0x18,&rest,4);memcpy(prepared+off+0x20,&travel,4);
  memcpy(prepared+off+0x28,&zero,4);memcpy(prepared+off+0x30,&sentinel,4);memcpy(prepared+off+8,&yes,4);
 }
 return 1;
}

int init_tune(void*p,const char*text,size_t size,int row)
{
 rally_drive*r=p;rally_car_spec spec[20];rally_car_setup setup={2,2,-1,2,2,2};
 return row>=0 && row<20 && rally_car_specs_read(text,size,spec)==20 && rally_car_tune(&r->tuning,spec+row,&setup,0,r->track.gearing,1);
}
