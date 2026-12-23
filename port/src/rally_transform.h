#ifndef OS_RALLY_TRANSFORM_H
#define OS_RALLY_TRANSFORM_H

#include <stdint.h>

typedef struct { int32_t axis[3][3]; } rally_rotation;

static const int16_t rally_turn_table[2048][2] = {
#include "rally_turn_table.inc"
};

/* STARTL 0x774f0 reads the table and 0x6dbf8 builds the rotation.
 * Each intermediate shift truncates a signed fixed-point product. */
static inline rally_rotation rally_rotation_make(const int angles[3])
{
    const int16_t *pitch=rally_turn_table[angles[0]&2047], *yaw=rally_turn_table[angles[1]&2047], *roll=rally_turn_table[angles[2]&2047];
    int sp=pitch[0], cp=pitch[1], sy=yaw[0], cy=yaw[1], sr=roll[0], cr=roll[1];
    int side=sy*sp>>14, front=cy*sp>>14;
    return (rally_rotation){{
        {(cr*cy-side*sr)>>14, sr*cp>>14, (front*sr+sy*cr)>>14},
        {-(cr*side+cy*sr)>>14, cr*cp>>14, (front*cr-sy*sr)>>14},
        {-cp*sy>>14, -sp, cy*cp>>14}
    }};
}

static inline void rally_rotate_fixed(const int32_t v[3],const rally_rotation *m,int32_t out[3])
{
    for(int k=0;k<3;k++){
        uint32_t dot=0;
        for(int i=0;i<3;i++)dot+=(uint32_t)v[i]*(uint32_t)m->axis[i][k];
        out[k]=(int32_t)dot>>14;
    }
}

static inline rally_rotation rally_rotation_join(const rally_rotation *first,const rally_rotation *second)
{
    rally_rotation result;
    for(int i=0;i<3;i++)rally_rotate_fixed(first->axis[i],second,result.axis[i]);
    return result;
}

static inline rally_rotation rally_rotation_inverse(const rally_rotation *rotation)
{
    rally_rotation inverse;
    for(int i=0;i<3;i++)for(int j=0;j<3;j++)inverse.axis[i][j]=rotation->axis[j][i];
    return inverse;
}

/* STRT3FX 0x8279f..0x827c9 composes the inverse transforms independently.
 * Camera-to-axle and negative block origin are rounded before addition. */
static inline void rally_block_eye(const rally_rotation *actor, const int relative[3],
                                   const int origin[3], const int angles[3], int eye[3])
{
    rally_rotation inverse_actor = rally_rotation_inverse(actor);
    rally_rotation block = rally_rotation_make(angles);
    rally_rotation inverse_block = rally_rotation_inverse(&block);
    int negative_relative[3], negative_origin[3], eye_actor[3], offset[3];
    for (int i=0; i<3; i++) {
        negative_relative[i] = -relative[i];
        negative_origin[i] = -origin[i];
    }
    rally_rotate_fixed(negative_relative,&inverse_actor,eye_actor);
    rally_rotate_fixed(eye_actor,&inverse_block,eye);
    rally_rotate_fixed(negative_origin,&inverse_block,offset);
    for (int i=0; i<3; i++) eye[i] += offset[i];
}

/* Model positions are local to the block. The matrix and its origin are
 * composed separately; the translation is truncated at each parent. */
static inline void rally_body_transform(const rally_rotation *actor,const rally_rotation *view,
                                        const int32_t relative[3],const int32_t block[3],
                                        const int angles[3],int32_t out[12])
{
    rally_rotation part=rally_rotation_make(angles);
    rally_rotation world=rally_rotation_join(&part,actor);
    rally_rotation camera=rally_rotation_join(&world,view);
    int32_t offset[3];
    rally_rotate_fixed(block,actor,offset);
    for(int i=0;i<3;i++){
        offset[i]=(int32_t)((uint32_t)offset[i]+(uint32_t)relative[i]);
        for(int j=0;j<3;j++)out[3*i+j]=camera.axis[i][j];
    }
    rally_rotate_fixed(offset,view,out+9);
}
#endif
