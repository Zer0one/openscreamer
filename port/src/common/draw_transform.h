#ifndef OS_DRAW_TRANSFORM_H
#define OS_DRAW_TRANSFORM_H

#include "common/maths.h"
#include <stdint.h>

typedef struct { int32_t axis[3][3]; } draw_rotation;

/* Signed Q14 sine and cosine in 1/2048 turns, computed once before main().
 * Truncating Q15 values with pi = 3.141592 and halving them gives the original
 * numbers except for the 13 one-unit roundings listed here. Apart from exact
 * zero, no Q15 sample below the clamp is nearer than 0.00014 to a whole number:
 * libm differences cannot change the result (port/tests/rally_turns.c). */
static int16_t turn_table[2048][2];

static inline int turn_q14(double value)
{
    int q15=(int)(value*32768.0);
    if(q15>32767)q15=32767;
    if(q15<-32767)q15=-32767;
    return q15>>1;
}

__attribute__((constructor)) static void turn_table_make(void)
{
    static const struct { int16_t angle; int8_t cosine, add; } rounding[]={
        {189,1,1},{531,1,-1},{683,1,-1},{746,1,-1},{796,1,-1},{802,0,1},{1155,1,-1},
        {1258,0,-1},{1368,0,-1},{1598,0,-1},{1742,1,1},{1913,0,1},{1921,1,1}
    };
    for(int i=0;i<2048;i++){
        double angle=i*3.141592/1024.0;
        turn_table[i][0]=(int16_t)turn_q14(sin(angle));
        turn_table[i][1]=(int16_t)turn_q14(cos(angle));
    }
    for(unsigned i=0;i<sizeof rounding/sizeof *rounding;i++)
        turn_table[rounding[i].angle][rounding[i].cosine]+=rounding[i].add;
}

/* STARTL 0x774f0 reads the table and 0x6dbf8 builds the rotation.
 * Each intermediate shift truncates a signed fixed-point product. */
static inline draw_rotation rotation_make(const int angles[3])
{
    const int16_t *pitch=turn_table[angles[0]&2047], *yaw=turn_table[angles[1]&2047], *roll=turn_table[angles[2]&2047];
    int sp=pitch[0], cp=pitch[1], sy=yaw[0], cy=yaw[1], sr=roll[0], cr=roll[1];
    int side=sy*sp>>14, front=cy*sp>>14;
    return (draw_rotation){{
        {(cr*cy-side*sr)>>14, sr*cp>>14, (front*sr+sy*cr)>>14},
        {-(cr*side+cy*sr)>>14, cr*cp>>14, (front*cr-sy*sr)>>14},
        {-cp*sy>>14, -sp, cy*cp>>14}
    }};
}

static inline void rotate_fixed(const int32_t v[3],const draw_rotation *m,int32_t out[3])
{
    for(int k=0;k<3;k++){
        uint32_t dot=0;
        for(int i=0;i<3;i++)dot+=(uint32_t)v[i]*(uint32_t)m->axis[i][k];
        out[k]=(int32_t)dot>>14;
    }
}

static inline draw_rotation rotation_join(const draw_rotation *first,const draw_rotation *second)
{
    draw_rotation result;
    for(int i=0;i<3;i++)rotate_fixed(first->axis[i],second,result.axis[i]);
    return result;
}

static inline draw_rotation rotation_inverse(const draw_rotation *rotation)
{
    draw_rotation inverse;
    for(int i=0;i<3;i++)for(int j=0;j<3;j++)inverse.axis[i][j]=rotation->axis[j][i];
    return inverse;
}

/* STRT3FX 0x8279f..0x827c9 composes the inverse transforms independently.
 * Camera-to-axle and negative block origin are rounded before addition. */
static inline void eye_of_block_by(const draw_rotation *inverse_actor, const draw_rotation *inverse_block,
                                      const int relative[3], const int origin[3], int eye[3])
{
    int negative_relative[3], negative_origin[3], eye_actor[3], offset[3];
    for (int i=0; i<3; i++) {
        negative_relative[i] = -relative[i];
        negative_origin[i] = -origin[i];
    }
    rotate_fixed(negative_relative,inverse_actor,eye_actor);
    rotate_fixed(eye_actor,inverse_block,eye);
    rotate_fixed(negative_origin,inverse_block,offset);
    for (int i=0; i<3; i++) eye[i] += offset[i];
}

static inline void eye_of_block(const draw_rotation *actor, const int relative[3],
                                   const int origin[3], const int angles[3], int eye[3])
{
    draw_rotation inverse_actor = rotation_inverse(actor);
    draw_rotation block = rotation_make(angles);
    draw_rotation inverse_block = rotation_inverse(&block);
    eye_of_block_by(&inverse_actor,&inverse_block,relative,origin,eye);
}

/* Model positions are local to the block. The matrix and its origin are
 * composed separately; the translation is truncated at each parent. */
static inline void part_transform(const draw_rotation *part,const draw_rotation *actor,const draw_rotation *view,
                                        const int32_t relative[3],const int32_t block[3],int32_t out[12])
{
    draw_rotation world=rotation_join(part,actor);
    draw_rotation camera=rotation_join(&world,view);
    int32_t offset[3];
    rotate_fixed(block,actor,offset);
    for(int i=0;i<3;i++){
        offset[i]=(int32_t)((uint32_t)offset[i]+(uint32_t)relative[i]);
        for(int j=0;j<3;j++)out[3*i+j]=camera.axis[i][j];
    }
    rotate_fixed(offset,view,out+9);
}

static inline void body_transform(const draw_rotation *actor,const draw_rotation *view,
                                        const int32_t relative[3],const int32_t block[3],
                                        const int angles[3],int32_t out[12])
{
    draw_rotation part=rotation_make(angles);
    part_transform(&part,actor,view,relative,block,out);
}
#endif
