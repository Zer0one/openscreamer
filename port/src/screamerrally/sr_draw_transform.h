#ifndef OS_RALLY_TRANSFORM_H
#define OS_RALLY_TRANSFORM_H

#include "common/maths.h"
#include <stdint.h>

typedef struct { int32_t axis[3][3]; } sr_rotation;

/* Signed Q14 sine and cosine in 1/2048 turns, computed once before main().
 * Truncating Q15 values with pi = 3.141592 and halving them gives the original
 * numbers except for the 13 one-unit roundings listed here. Apart from exact
 * zero, no Q15 sample below the clamp is nearer than 0.00014 to a whole number:
 * libm differences cannot change the result (port/tests/rally_turns.c). */
static int16_t sr_turn_table[2048][2];

static inline int sr_turn_q14(double value)
{
    int q15=(int)(value*32768.0);
    if(q15>32767)q15=32767;
    if(q15<-32767)q15=-32767;
    return q15>>1;
}

__attribute__((constructor)) static void sr_turn_table_make(void)
{
    static const struct { int16_t angle; int8_t cosine, add; } rounding[]={
        {189,1,1},{531,1,-1},{683,1,-1},{746,1,-1},{796,1,-1},{802,0,1},{1155,1,-1},
        {1258,0,-1},{1368,0,-1},{1598,0,-1},{1742,1,1},{1913,0,1},{1921,1,1}
    };
    for(int i=0;i<2048;i++){
        double angle=i*3.141592/1024.0;
        sr_turn_table[i][0]=(int16_t)sr_turn_q14(sin(angle));
        sr_turn_table[i][1]=(int16_t)sr_turn_q14(cos(angle));
    }
    for(unsigned i=0;i<sizeof rounding/sizeof *rounding;i++)
        sr_turn_table[rounding[i].angle][rounding[i].cosine]+=rounding[i].add;
}

/* STARTL 0x774f0 reads the table and 0x6dbf8 builds the rotation.
 * Each intermediate shift truncates a signed fixed-point product. */
static inline sr_rotation sr_rotation_make(const int angles[3])
{
    const int16_t *pitch=sr_turn_table[angles[0]&2047], *yaw=sr_turn_table[angles[1]&2047], *roll=sr_turn_table[angles[2]&2047];
    int sp=pitch[0], cp=pitch[1], sy=yaw[0], cy=yaw[1], sr=roll[0], cr=roll[1];
    int side=sy*sp>>14, front=cy*sp>>14;
    return (sr_rotation){{
        {(cr*cy-side*sr)>>14, sr*cp>>14, (front*sr+sy*cr)>>14},
        {-(cr*side+cy*sr)>>14, cr*cp>>14, (front*cr-sy*sr)>>14},
        {-cp*sy>>14, -sp, cy*cp>>14}
    }};
}

static inline void sr_rotate_fixed(const int32_t v[3],const sr_rotation *m,int32_t out[3])
{
    for(int k=0;k<3;k++){
        uint32_t dot=0;
        for(int i=0;i<3;i++)dot+=(uint32_t)v[i]*(uint32_t)m->axis[i][k];
        out[k]=(int32_t)dot>>14;
    }
}

static inline sr_rotation sr_rotation_join(const sr_rotation *first,const sr_rotation *second)
{
    sr_rotation result;
    for(int i=0;i<3;i++)sr_rotate_fixed(first->axis[i],second,result.axis[i]);
    return result;
}

static inline sr_rotation sr_rotation_inverse(const sr_rotation *rotation)
{
    sr_rotation inverse;
    for(int i=0;i<3;i++)for(int j=0;j<3;j++)inverse.axis[i][j]=rotation->axis[j][i];
    return inverse;
}

/* STRT3FX 0x8279f..0x827c9 composes the inverse transforms independently.
 * Camera-to-axle and negative block origin are rounded before addition. */
static inline void sr_block_eye_by(const sr_rotation *inverse_actor, const sr_rotation *inverse_block,
                                      const int relative[3], const int origin[3], int eye[3])
{
    int negative_relative[3], negative_origin[3], eye_actor[3], offset[3];
    for (int i=0; i<3; i++) {
        negative_relative[i] = -relative[i];
        negative_origin[i] = -origin[i];
    }
    sr_rotate_fixed(negative_relative,inverse_actor,eye_actor);
    sr_rotate_fixed(eye_actor,inverse_block,eye);
    sr_rotate_fixed(negative_origin,inverse_block,offset);
    for (int i=0; i<3; i++) eye[i] += offset[i];
}

static inline void sr_block_eye(const sr_rotation *actor, const int relative[3],
                                   const int origin[3], const int angles[3], int eye[3])
{
    sr_rotation inverse_actor = sr_rotation_inverse(actor);
    sr_rotation block = sr_rotation_make(angles);
    sr_rotation inverse_block = sr_rotation_inverse(&block);
    sr_block_eye_by(&inverse_actor,&inverse_block,relative,origin,eye);
}

/* Model positions are local to the block. The matrix and its origin are
 * composed separately; the translation is truncated at each parent. */
static inline void sr_part_transform(const sr_rotation *part,const sr_rotation *actor,const sr_rotation *view,
                                        const int32_t relative[3],const int32_t block[3],int32_t out[12])
{
    sr_rotation world=sr_rotation_join(part,actor);
    sr_rotation camera=sr_rotation_join(&world,view);
    int32_t offset[3];
    sr_rotate_fixed(block,actor,offset);
    for(int i=0;i<3;i++){
        offset[i]=(int32_t)((uint32_t)offset[i]+(uint32_t)relative[i]);
        for(int j=0;j<3;j++)out[3*i+j]=camera.axis[i][j];
    }
    sr_rotate_fixed(offset,view,out+9);
}

static inline void sr_body_transform(const sr_rotation *actor,const sr_rotation *view,
                                        const int32_t relative[3],const int32_t block[3],
                                        const int angles[3],int32_t out[12])
{
    sr_rotation part=sr_rotation_make(angles);
    sr_part_transform(&part,actor,view,relative,block,out);
}
#endif
