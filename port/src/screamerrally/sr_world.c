/* Screamer Rally track queries, translated from STARTL 0x21b00 and 0x22bfc.
 * MMP pointers on disk are file offsets. UNR vertex offsets are object-relative,
 * while the collision face list and its entries are relative to the first block. */
#include "screamerrally/sr_world.h"
#include "common/maths.h"
#include <string.h>

static uint16_t sr_word(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static uint32_t sr_dword(const uint8_t *p)
{
    return sr_word(p) | (uint32_t)sr_word(p + 2) << 16;
}

static float sr_real(const uint8_t *p)
{
    uint32_t bits = sr_dword(p);
    float f;
    memcpy(&f, &bits, sizeof f);
    return f;
}

static const uint8_t *sr_span(sr_world_bytes data, size_t at, size_t size)
{
    return at <= data.size && size <= data.size - at ? data.data + at : NULL;
}

int sr_world_map_init(sr_world_map *map, sr_world_bytes mmp, sr_world_bytes unr)
{
    if (!map || !mmp.data || mmp.size < 1024 || !unr.data || unr.size < 8) return 0;
    uint32_t count = sr_dword(unr.data + 4);
    if (!count || count > (unr.size - 8) / 4) return 0;
    size_t header = 8 + (size_t)count * 4;
    uint32_t size = sr_dword(unr.data);
    if (!size || size > unr.size - header) return 0;
    *map = (sr_world_map){.mmp=mmp, .objects={unr.data+header,size},
                            .offsets={unr.data+8,header-8}};
    return 1;
}

static int sr_cell_index(int coord)
{
    return (int32_t)((uint32_t)coord + 0x100000u) >> 13;
}

static const uint8_t *sr_cell_at(const sr_world_map *map, int x, int z)
{
    if ((unsigned)x >= 256 || (unsigned)z >= 256) return NULL;
    uint32_t row = sr_dword(map->mmp.data + 4*z);
    if (!row || row == UINT32_MAX) return NULL;
    const uint8_t *cell = sr_span(map->mmp,(size_t)row + 4*x,4);
    if (!cell || !sr_dword(cell) || sr_dword(cell)==UINT32_MAX) return NULL;
    return sr_span(map->mmp,sr_dword(cell),40);
}

int sr_map_nearest(sr_world_map *map, int walls, int x, int z, float record[7])
{
    const int cx = sr_cell_index(x), cz = sr_cell_index(z);
    int32_t best = 0x7ffffff8;
    const uint8_t *hit = NULL;
    size_t stride = walls ? 28 : 12;
    for (int row=cz-1; row<=cz+1; row++) {
        for (int col=cx-1; col<=cx+1; col++) {
            const uint8_t *cell = sr_cell_at(map,col,row);
            if (!cell) continue;
            uint32_t count = sr_dword(cell + (walls ? 32 : 28));
            size_t at = sr_dword(cell + (walls ? 12 : 8));
            if (at > map->mmp.size || count > (map->mmp.size-at)/stride) continue;
            const uint8_t *p = map->mmp.data + at;
            for (uint32_t i=0; i<count; i++,p+=stride) {
                uint32_t dx = sr_dword(p+4)-(uint32_t)x, dz = sr_dword(p+8)-(uint32_t)z;
                int32_t distance = (int32_t)(dx*dx+dz*dz);
                if (distance < best) { best=distance; hit=p; }
            }
        }
    }
    const uint8_t **last = walls ? &map->last_wall : &map->last_direction;
    if (hit) *last=hit;
    const uint8_t *p=*last;
    if (p) {
        float angle=sr_real(p);
        if (!walls) {
            if (map->flags & 8) angle += 3.14159274f;
            if (angle >= 6.28318548f) angle -= 6.28318548f;
        }
        record[0]=angle;
        for (size_t i=1; i<stride/4; i++) record[i]=(float)(int32_t)sr_dword(p+4*i);
    }
    return hit != NULL;
}

/* Products and differences in the triangle routines use 32-bit registers. */
typedef struct { uint32_t x, y, z; } point;

static int sr_inside_edge(point a, point b, uint32_t x, uint32_t z)
{
    return (int32_t)((a.x-b.x)*(z-a.z)+(b.z-a.z)*(x-a.x)) >= 0;
}

static void sr_rotate(int32_t x, int32_t z, double c, double s, int32_t *rx, int32_t *rz)
{
    *rx=(int32_t)(x*c+z*s);
    *rz=(int32_t)(z*c-x*s);
}

static int sr_face_hit(const uint8_t *face, sr_world_bytes verts, point pos, int32_t px, int32_t pz,
                    int only, double c, double s, int *height, int normal[3])
{
    int count = sr_word(face+6)==4 ? 4 : 3;
    point v[4];
    int32_t minx=INT32_MAX, maxx=INT32_MIN, minz=INT32_MAX, maxz=INT32_MIN;
    for (int i=0;i<count;i++) {
        const uint8_t *p=sr_span(verts,sr_word(face+8+i*2),6);
        if (!p) return 0;
        v[i]=(point){pos.x+(int16_t)sr_word(p),pos.y+(int16_t)sr_word(p+2),pos.z+(int16_t)sr_word(p+4)};
        int32_t x=(int32_t)v[i].x, z=(int32_t)v[i].z;
        if (x<minx) minx=x;
        if (x>maxx) maxx=x;
        if (z<minz) minz=z;
        if (z>maxz) maxz=z;
    }
    if (px<minx || px>maxx || pz<minz || pz>maxz) return 0;
    for (int i=1;i<count-1;i++) {
        point a=v[0], b=v[i], d=v[i+1];
        if (!sr_inside_edge(a,b,px,pz) || !sr_inside_edge(b,d,px,pz) || !sr_inside_edge(d,a,px,pz)) continue;
        if (only) return 1;
        point u={a.x-b.x,a.y-b.y,a.z-b.z}, w={a.x-d.x,a.y-d.y,a.z-d.z};
        int32_t nx=(int32_t)(u.y*w.z-u.z*w.y), ny=(int32_t)(u.z*w.x-u.x*w.z);
        int32_t nz=(int32_t)(u.x*w.y-u.y*w.x);
        if (!ny) return 0;
        int32_t numerator=(int32_t)(0u-((px-b.x)*nx+(pz-b.z)*nz));
        *height=(int32_t)(b.y+(uint32_t)((int64_t)numerator/ny));
        sr_rotate(nx,nz,c,-s,&normal[0],&normal[2]);
        normal[1]=ny;
        return 1;
    }
    return 0;
}

static int sr_piece_hit(const sr_world_map *map, const uint8_t *piece, int x, int z,
                     int only, int *height, int normal[3])
{
    const uint8_t *offset=sr_span(map->offsets,(size_t)sr_dword(piece)*4,4);
    if (!offset) return 0;
    size_t obj=sr_dword(offset);
    const uint8_t *header=sr_span(map->objects,obj,28);
    if (!header) return 0;
    size_t base=obj+sr_dword(header+24);
    const uint8_t *block=sr_span(map->objects,base,44);
    if (!block) return 0;
    point pos={sr_dword(piece+8),sr_dword(piece+12),sr_dword(piece+16)};
    uint32_t dx=(uint32_t)x-pos.x, dz=(uint32_t)z-pos.z;
    uint32_t bx=dx-(int16_t)sr_word(block+4), bz=dz-(int16_t)sr_word(block+8);
    uint32_t radius=sr_dword(block);
    if ((int32_t)(bx*bx+bz*bz)>(int32_t)(radius*radius)) return 0;
    size_t vertices=obj+sr_dword(block+28), list=base+sr_dword(block+40);
    uint32_t count=sr_dword(block+20);
    if (vertices>=map->objects.size || list>map->objects.size || count>(map->objects.size-list)/2) return 0;
    sr_world_bytes verts={map->objects.data+vertices,map->objects.size-vertices};
    float turn=(float)((double)(int32_t)sr_dword(piece+24)*(1./1024.)*3.14159274f);
    double c=cos(turn),s=sin(turn);
    int32_t rx,rz;
    sr_rotate((int32_t)dx,(int32_t)dz,c,s,&rx,&rz);
    uint32_t px=rx+pos.x,pz=rz+pos.z;
    for (int attempt=0;attempt<5;attempt++,px+=4,pz+=4) {
        for (uint32_t i=0;i<count;i++) {
            const uint8_t *f=sr_span(map->objects,base+sr_word(map->objects.data+list+2*i),16);
            if (f && sr_face_hit(f,verts,pos,(int32_t)px,(int32_t)pz,only,c,s,height,normal)) return 1;
        }
    }
    return 0;
}

int sr_map_ground(const sr_world_map *map, int only, int x, int z,
                     int *height, int normal[3], int *kind)
{
    static const int cells[9][2]={{0,0},{1,0},{-1,0},{0,1},{0,-1},{1,1},{-1,-1},{1,-1},{-1,1}};
    int cx=sr_cell_index(x),cz=sr_cell_index(z);
    *height=0;
    for (int i=0;i<9;i++) {
        const uint8_t *cell=sr_cell_at(map,cx+cells[i][0],cz+cells[i][1]);
        if (!cell) continue;
        size_t base=sr_dword(cell);
        uint32_t count=sr_dword(cell+20);
        if (base>map->mmp.size || count>(map->mmp.size-base)/64) continue;
        for (uint32_t j=0;j<count;j++) {
            const uint8_t *p=map->mmp.data+base+64*j;
            if (sr_piece_hit(map,p,x,z,only,height,normal)) {
                *kind=(int32_t)sr_dword(p+60);
                return 1;
            }
        }
    }
    return 0;
}
