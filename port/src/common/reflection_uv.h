#ifndef OS_REFLECTION_UV_H
#define OS_REFLECTION_UV_H
#include "common/maths.h"
enum { OS_REFLECTION_LOCAL, OS_REFLECTION_S2_MAP, OS_REFLECTION_RALLY, OS_REFLECTION_S2_GLIDE_MAP, OS_REFLECTION_RALLY_SOFTWARE };

/* STRT3FX 0xbb6f0 rotates each stored float normal using the published
 * block matrix. The reflection loop at 0xbb5f0 reads integer vertices,
 * retains the x87 quotient for the dot and reloads a float for subtraction. */
static inline void rally_reflected_vertex(float x,float y,float z,const float normal[3],
                                          const float matrix[4][3],float uv[2])
{
    const float factor=.000061035f*16384.f;
    float n[3];
    for(int k=0;k<3;k++){
        double a=normal[0]*(double)(matrix[0][k]*factor);
        double b=normal[1]*(double)(matrix[1][k]*factor);
        double c=normal[2]*(double)(matrix[2][k]*factor);
        n[k]=(float)((a+b)+c);
    }
    double vx=rintf(x),vy=rintf(y),vz=rintf(z);
    double length=sqrt(vx*vx+vy*vy+vz*vz);
    if(length==0){uv[0]=uv[1]=0;return;}
    vx/=length;vy/=length;vz/=length;
    double twice=2.*(vx*n[0]+vy*n[1]+vz*n[2]);
    uv[0]=(float)lrint(127.*((float)vx-twice*n[0]))/127.f;
    uv[1]=(float)lrint(127.*((float)vz-twice*n[2]))/127.f;
}

/* The sequels store view coordinates as left, up, backward. The original
 * routine writes the first and third reflected components (Rally 0xbb5f0).
 * Host vertices and normals below are already in right/up/forward view space. */
static inline void os_reflection_direction(float x, float y, float z,
                                           float nx, float ny, float nz,
                                           float roll_cos, float roll_sin,
                                           int profile, float uv[2])
{
    float length = fmaxf(1.0f, sqrtf(x*x + y*y + z*z));
    x /= length; y /= length; z /= length;
    float dot2 = 2.0f * (x*nx + y*ny + z*nz);
    float rx = dot2*nx - x;
    if (profile == OS_REFLECTION_LOCAL) {
        float ry = dot2*ny - y;
        uv[0] = rx*roll_cos - ry*roll_sin;
        uv[1] = ry*roll_cos + rx*roll_sin;
    } else {
        uv[0] = -rx;
        uv[1] = z - dot2*nz;
    }
}

/* Camera-space reflection component to host texture texels. S2's shared
 * 128-texel map replaces an 8-texel face material, hence its factor 16.
 * Rally already stores a 128-texel face material. No frontend ownership. */
static inline float os_reflection_texel(float direction,float scroll,
                                        unsigned face_extent,int profile)
{
    /* Both sequels pack integer UVs before adding the origin and slide. */
    float component=127.f*direction;
    if (profile != OS_REFLECTION_LOCAL)
        component = (float)lrint(127.0 * (double)direction);
    float extent = (float)face_extent;
    /* START65H 0xe2e98..0xe2eab packs eight subtexels per coordinate.
     * Its span consumes the packed unit directly and wraps at 128. */
    if (profile == OS_REFLECTION_RALLY_SOFTWARE)
        return 127.f + component - scroll;
    if (profile == OS_REFLECTION_S2_MAP)
        extent *= 16.f;
    else if (profile == OS_REFLECTION_S2_GLIDE_MAP)
        extent = 128.f; /* Shared map. Glide consumes the packed UV at unit scale. */
    return (127.f + component - scroll) * extent / 256.f;
}
#endif
