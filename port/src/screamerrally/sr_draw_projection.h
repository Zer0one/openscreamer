#ifndef OS_RALLY_PROJECTION_H
#define OS_RALLY_PROJECTION_H

#include "common/maths.h"
#include <stdint.h>

/* The high-resolution material writers check the signed packed Y span
 * before clipping to the screen. Flat colour subtracts bottom from top,
 * preserving INT32_MIN in its NEG at a height of exactly 32768. */
static inline int sr_face_height_visible(int height, int flat, int high_resolution)
{
    return !high_resolution || height < 0x7ff0 || (flat && height == 0x8000);
}

/* DOS stores a projected vertex as two signed words. Both IMULs keep
 * their low dword. The indexed renderers wrap X, while 65K and Glide
 * substitute the packed 0x10001000 marker on horizontal ADD overflow. */
static inline void sr_project_words(int64_t vx,int64_t vy,int64_t depth,
                                      int scale,int centre,int mirror,int check_overflow,int xy[2])
{
    int64_t reciprocal=0x800000/depth;
    int64_t dx=(int64_t)(int32_t)(vx*reciprocal)*scale;
    int64_t pos=dx+(160*scale-1)*65536;
    if(check_overflow && (dx<INT32_MIN || dx>INT32_MAX || pos<INT32_MIN || pos>INT32_MAX)){
        xy[0]=xy[1]=4096;
        return;
    }
    int shift=(scale==2?15:16)+mirror;
    xy[0]=(int32_t)pos>>16;
    xy[1]=(int16_t)(centre+((int32_t)(-vy*reciprocal)>>shift));
}

/* a vertex's row from the eye line in 320 x 200 (STARTL 0x83428) */
static inline int sr_low_row(float y,float z)
{
    return (int32_t)(-llrintf(y)*(0x800000/(llrintf(z)+128)))>>16;
}

/* The face test in block space uses the eye shifted by the block's center, so
 * a car seen from its own bonnet lists panels that are turned away on screen.
 * The software span writers leave such a polygon empty. STRT3FX tests vehicle
 * faces before Glide (0xce3ac..0xce402): the first three packed corners, twice
 * the signed area, drawn down to -20. Its mirror and the scenery skip the test. */
static inline int sr_face_turned_away(const float points[][3], int count, int glide)
{
    if (glide) {
        int x[3], y[3];
        for (int i = 0; i < 3; ++i) { x[i] = (int)points[i][0]; y[i] = (int)points[i][1]; }
        return (int64_t)(x[0]-x[1])*(y[0]-y[2])-(int64_t)(y[0]-y[1])*(x[0]-x[2]) < -20;
    }
    double area = 0;
    for (int i = 1; i + 1 < count; ++i)
        area += ((double)points[i][0]-points[0][0])*((double)points[i+1][1]-points[0][1]) -
                ((double)points[i][1]-points[0][1])*((double)points[i+1][0]-points[0][0]);
    return area < 0;
}

/* Bounds are tested on DOS packed words before the viewport lookup.
 * Some material writers preserve the Y in the leftmost packed vertex
 * until after the horizontal subtraction (START65H 0xda01c). */
typedef struct {
    int left, right, top, bottom;
} sr_face_bounds;

static inline int sr_face_extents_visible(const float points[][3], int count,
                                            int type, int highcolour, int high_resolution,
                                            sr_face_bounds *bounds)
{
    int left = (int)points[0][0], right = left;
    int top = (int)points[0][1], bottom = top;
    unsigned left_low = (uint16_t)top;
    for (int i = 1; i < count; i++) {
        int x = (int)points[i][0], y = (int)points[i][1];
        if (x < left || (x == left && (uint16_t)y < left_low)) {
            left = x;
            left_low = (uint16_t)y;
        }
        if (x > right) right = x;
        if (y < top) top = y;
        if (y > bottom) bottom = y;
    }
    if (bounds) *bounds = (sr_face_bounds){left,right,top,bottom};
    if (!sr_face_height_visible(bottom - top, type == 128, high_resolution)) return 0;
    int keep_y = highcolour ? type == 64 || type == 256 || type == 288 : type == 208;
    int64_t span = (right - left) * INT64_C(65536);
    if (keep_y) span += (int)(uint16_t)bottom - (int)left_low;
    if (highcolour && type != 128) span = -span;
    if (span < INT32_MIN || span > INT32_MAX) return 0;
    /* NEG leaves INT32_MIN negative for the following signed compare. */
    return !high_resolution || span == INT32_MIN || (span > -0x7ff00000 && span < 0x7ff00000);
}

/* STRT3FX 7aae0 and 7ab44 project onto signed integer coordinates
 * before the main or rear-view screen lookup. */
static inline void sr_glide_project_logical(float x, float y, float z, int crossing,
                                              int mirror, int centre_y, float screen[3])
{
    int64_t depth = llrintf(z) + 128;
    int64_t vx = llrintf(x), vy = llrintf(y);
    if (mirror) vx = -vx;
    int xy[2];
    if (crossing) {
        xy[0] = (int)(319 + vx);
        xy[1] = (int)(centre_y - (mirror ? vy : 2*vy));
    } else sr_project_words(vx,vy,depth,2,centre_y,mirror,1,xy);
    screen[0] = (float)xy[0];
    screen[1] = (float)xy[1];
    screen[2] = 1.f / (float)depth;
}

static inline void sr_glide_viewport(float point[3], int mirror, int width, int height)
{
    if (mirror) {
        point[0] = (float)((((int)point[0]+322)>>1)-161);
        point[1] = (float)((28+point[1])*1.2)-34.f;
    } else {
        point[0] *= (float)width / 640.f;
        point[1] *= (float)height / 400.f;
    }
}

/* START65H 6a3d0..6a41b. The software editions scale both axes
 * before rounding to their own 320- or 640-column raster. */
static inline int sr_clipped_screen_axis(int64_t delta,int centre)
{
    /* The near-edge walkers add the centre as a signed 16-bit value. */
    int result=(int16_t)delta+centre;
    return result>INT16_MAX || result<INT16_MIN ? INT16_MAX : result;
}

/* The ordinary textured near walker (START65H 0xdb678) rejects the
 * entire polygon if either signed word addition overflows. The
 * environment-map and flat-colour walkers use different instructions. */
static inline int sr_textured_axis(int coordinate,int scale,int centre,int *out)
{
    int displacement=(int16_t)coordinate*scale;
    if(displacement<INT16_MIN || displacement>INT16_MAX)return 0;
    int pixel=displacement+centre;
    if(pixel<INT16_MIN || pixel>INT16_MAX)return 0;
    *out=pixel;
    return 1;
}

static inline int sr_textured_near(int x,int y,int scale,int mirror,int centre,float out[3])
{
    int sx,sy;
    int vertical=-y;
    if(mirror && scale==1)vertical>>=1;
    if(!sr_textured_axis(x,scale,160*scale-1,&sx) ||
       !sr_textured_axis(vertical,mirror?1:scale,centre,&sy))return 0;
    out[0]=(float)sx;out[1]=(float)sy;out[2]=1.f/128.f;
    return 1;
}

/* Original near-edge output before the Glide viewport lookup. Flat RGB565
 * faces narrow the interpolated coordinates before dividing and always
 * write the low word. Environment and indexed flat faces add the centre
 * in a signed word; only the indexed flat walker drops an overflowing face. */
static inline int sr_material_near(int type, int highcolour, int x, int y,
                                      int scale, int mirror, int centre, float out[3])
{
    if (type != 128 && type != 160)
        return sr_textured_near(x, y, scale, mirror, centre, out);

    int cx = 160*scale - 1;
    int flat_rgb = type == 128 && highcolour;
    int dx = flat_rgb ? -(int16_t)-x : x*scale;
    int dy = -(flat_rgb ? (int16_t)y : y)*scale;
    if (mirror) dy >>= 1;
    if (flat_rgb) {
        out[0] = (float)(int16_t)(cx + dx);
        out[1] = (float)(int16_t)(centre + dy);
    } else {
        int sx = (int16_t)dx + cx, sy = (int16_t)dy + centre;
        if (type == 128 && (sx > INT16_MAX || sy > INT16_MAX || sy < INT16_MIN))
            return 0;
        out[0] = (float)sr_clipped_screen_axis(dx, cx);
        out[1] = (float)sr_clipped_screen_axis(dy, centre);
    }
    out[2] = 1.f / 128.f;
    return 1;
}

static inline void sr_project_software(float x,float y,float z,int crossing,
                                          int scale,int centre,int highcolour,float screen[3])
{
    int64_t depth=llrintf(z)+128;
    int64_t vx=llrintf(x), vy=llrintf(y);
    int centre_x=160*scale-1;
    screen[2]=1.f/(float)depth;
    if(crossing){
        screen[0]=(float)sr_clipped_screen_axis(vx*scale,centre_x);
        screen[1]=(float)sr_clipped_screen_axis(-vy*scale,centre);
        return;
    }
    int xy[2];
    sr_project_words(vx,vy,depth,scale,centre,0,highcolour,xy);
    screen[0]=(float)xy[0];
    screen[1]=(float)xy[1];
}

/* STARTL 0x6f4bc, STARTH 0x6f8e0 and their 65K counterparts. The
 * software renderer mirrors the completed row, so X stays in camera space. */
static inline void sr_project_software_mirror(float x,float y,float z,int crossing,int scale,int highcolour,float screen[3])
{
    int64_t depth=llrintf(z)+128;
    int64_t vx=llrintf(x),vy=llrintf(y);
    int centre=(int)(35*scale*.65);
    int xy[2];
    if(crossing){xy[0]=(int)(160*scale-1+vx);xy[1]=(int)(centre-vy);}
    else sr_project_words(vx,vy,depth,scale,centre,1,highcolour,xy);
    screen[0]=(float)xy[0];
    screen[1]=(float)xy[1];
    screen[2]=1.f/(float)depth;
}

/* The far-plane walkers interpolate from the inside endpoint and divide
 * each transverse coordinate before applying the resolution multiplier. */
static inline int64_t sr_plane_coordinate(int64_t inside, int64_t delta,
                                             int64_t distance, int64_t span)
{
    return inside + delta * distance / span;
}

/* Glide keeps mesh UV words unscaled through both clipping stages.
 * Software packets use eight packed units per host texture coordinate. */
static inline float sr_packet_unit(int glide, int extent)
{
    return glide ? extent / 256.f : .125f;
}

static inline float sr_plane_texel(float inside, float outside, float unit,
                                       int64_t distance, int64_t span)
{
    if (unit == 0.f) return 0.f;
    int base = (int)floorf(inside/unit);
    int delta = (int)floorf((outside-inside)/unit);
    return (float)(int16_t)sr_plane_coordinate(base,delta,distance,span) * unit;
}

static inline int sr_far_axis(int coordinate, int scale, int centre)
{
    int pixel;
    return sr_textured_axis(coordinate,scale,centre,&pixel) ? pixel : INT16_MAX;
}

static inline void sr_material_far(int type, int highcolour, int x, int y, int far_z,
                                      int scale, int mirror, int centre, float out[3])
{
    int divisor = -(far_z+128);
    int dx = (int32_t)((uint32_t)-((int64_t)x)*128u) / divisor;
    int dy = (int32_t)((uint32_t)y*128u) / divisor;
    int cx = 160*scale-1;
    if (type == 128 || type == 160) {
        int flat_rgb = type == 128 && highcolour;
        int vertical = dy*scale;
        if (mirror) vertical >>= 1;
        out[0] = (float)sr_clipped_screen_axis(dx*(flat_rgb?1:scale),cx);
        out[1] = (float)(flat_rgb ? (int16_t)(vertical+centre) : sr_clipped_screen_axis(vertical,centre));
    } else {
        if (mirror && scale==1) dy >>= 1;
        out[0] = (float)sr_far_axis(dx,scale,cx);
        out[1] = (float)sr_far_axis(dy,mirror?1:scale,centre);
    }
    out[2] = 1.f/(float)(far_z+128);
}

/* Both directions of the original edge walk truncate from the endpoint
 * inside the view. Reversing the subtraction can move the clipped result. */
static inline int64_t sr_near_coordinate(float inside, float outside,
                                            int64_t zi, int64_t zo)
{
    int64_t a = llrintf(inside), b = llrintf(outside);
    return sr_plane_coordinate(a,b-a,zi,zi-zo);
}
#endif
