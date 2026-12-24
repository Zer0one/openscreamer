#ifndef OS_RALLY_VISIBILITY_H
#define OS_RALLY_VISIBILITY_H

#include <stdint.h>

enum { RALLY_VIS_COUNT=40256, RALLY_VIS_ORIGIN=40128 };

/* STARTL 0x6f672..0x6f693. EAX and EBX are added before the final
 * signed comparison with the third product. The eye includes block+4. */
static inline int rally_face_front(const int vertex[3], const int eye[3], const int normal[3])
{
    uint32_t product[3];
    for (int i=0; i<3; i++)
        product[i]=((uint32_t)vertex[i]-(uint32_t)eye[i])*(uint32_t)normal[i];
    return (int64_t)(int32_t)(product[0]+product[1])+(int32_t)product[2]>=0;
}

/* STARTL 0x6f757..0x6f8c2. The two passes use X on all four
 * corners, then Y on the first three and X again on the fourth.
 * Triangles repeat the first vertex in the fourth on-disk slot. */
static inline int rally_visibility_decision(const int32_t *table,int radius,const int32_t point[4][3])
{
    int unknown=0;
    for(int pass=0;pass<2;pass++){
        for(int i=0;i<4;i++){
            int64_t delta=(int64_t)point[i][2]-radius;
            if(delta>=0)continue;
            if(delta < -RALLY_VIS_ORIGIN){
                /* A read before VIS.TAB depends on the executable's memory. */
                unknown=1;
                continue;
            }
            int index=RALLY_VIS_ORIGIN+(int)delta;
            int width=table?table[index]:(RALLY_VIS_COUNT-index)*81/128;
            int64_t coordinate=point[i][pass && i!=3];
            if(coordinate<0)coordinate=-coordinate;
            if((int64_t)width+radius>=coordinate)return 1;
        }
    }
    return unknown?-1:0;
}
#endif
