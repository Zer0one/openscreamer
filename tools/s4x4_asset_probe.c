/* Offline 4x4 geometry preview using POD's native, host-independent GPU API.
 * Inputs are the bounded PLY exports of s4x4_terrain.py and s4x4_model.py.
 * Point-only inputs use glyphs. Supplied terrain or vehicle faces form surfaces. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "glide_gpu.h"

enum { WIDTH = 800, HEIGHT = 600, MAX_VERTICES = 1048576, MAX_FACES = 2097152 };
typedef struct { float x, y, z; } point;
typedef struct { unsigned index[3]; } face;

static pod_glide_vertex project(point source, const point *center, float scale,
                                float low, float high)
{
    float x = source.x-center->x, y = source.y-center->y, z = source.z-center->z;
    float horizontal = 0.8f*x-0.6f*z;
    float depth = 0.6f*x+0.8f*z;
    float vertical = 0.94f*y+0.34f*depth;
    float height = high>low ? (source.y-low)/(high-low) : 0.5f;
    pod_glide_vertex result = {0};
    result.x = WIDTH*0.5f+horizontal*scale;
    result.y = HEIGHT*0.5f-vertical*scale;
    result.ooz = 32768.0f+(0.94f*depth-0.34f*y)*scale*24.0f;
    result.r = 80.0f+height*140.0f;
    result.g = 120.0f+height*100.0f;
    result.b = 100.0f+height*120.0f;
    result.a = 255.0f;
    return result;
}

int main(int argc, char **argv)
{
    if (argc!=3) {
        fprintf(stderr,"Usage: %s input.ply output.ppm\n",argv[0]);
        return 2;
    }
    FILE *input=fopen(argv[1],"r");
    if (!input) { perror("PLY"); return 1; }
    char line[512];
    size_t vertices=0,faces=0;
    int ascii=0,header=0;
    if (!fgets(line,sizeof line,input) || strcmp(line,"ply\n")) {
        fclose(input);return 1;
    }
    for (int count=0;count<128 && fgets(line,sizeof line,input);count++) {
        if (!strcmp(line,"format ascii 1.0\n"))ascii=1;
        if (sscanf(line,"element vertex %zu",&vertices)==1 && vertices>MAX_VERTICES)break;
        if (sscanf(line,"element face %zu",&faces)==1 && faces>MAX_FACES)break;
        if (!strcmp(line,"end_header\n")) {header=1;break;}
    }
    if (!header || !ascii || !vertices || vertices>MAX_VERTICES || faces>MAX_FACES) {
        fclose(input);return 1;
    }
    point *points=calloc(vertices,sizeof *points);
    face *triangles=calloc(faces ? faces : 1,sizeof *triangles);
    uint8_t *pixels=malloc(WIDTH*HEIGHT*4);
    int failed=!points || !triangles || !pixels;
    point low={INFINITY,INFINITY,INFINITY},high={-INFINITY,-INFINITY,-INFINITY};
    for (size_t i=0;!failed && i<vertices;i++) {
        point *p=points+i;
        failed=!fgets(line,sizeof line,input) ||
               sscanf(line,"%f %f %f",&p->x,&p->y,&p->z)!=3 ||
               !isfinite(p->x) || !isfinite(p->y) || !isfinite(p->z);
        if (failed)break;
        low.x=fminf(low.x,p->x);low.y=fminf(low.y,p->y);low.z=fminf(low.z,p->z);
        high.x=fmaxf(high.x,p->x);high.y=fmaxf(high.y,p->y);high.z=fmaxf(high.z,p->z);
    }
    for (size_t i=0;!failed && i<faces;i++) {
        unsigned count=0;
        face *f=triangles+i;
        failed=!fgets(line,sizeof line,input) ||
               sscanf(line,"%u %u %u %u",&count,&f->index[0],&f->index[1],&f->index[2])!=4 ||
               count!=3 || f->index[0]>=vertices || f->index[1]>=vertices || f->index[2]>=vertices;
    }
    fclose(input);
    /* Keep centering and projection arithmetic bounded for external PLYs. */
    if (!failed && (fabsf(low.x)>1e12f || fabsf(low.y)>1e12f || fabsf(low.z)>1e12f ||
                    fabsf(high.x)>1e12f || fabsf(high.y)>1e12f || fabsf(high.z)>1e12f))
        failed=1;
    char error[256]={0};
    pod_glide_gpu *gpu=failed ? NULL : pod_glide_gpu_open(WIDTH,HEIGHT,error,sizeof error);
    if (!gpu) {fprintf(stderr,"Preview failed: %s\n",failed?"invalid geometry":error);failed=1;}
    if (!failed) {
        point center={(low.x+high.x)*0.5f,(low.y+high.y)*0.5f,(low.z+high.z)*0.5f};
        float extent=fmaxf(high.x-low.x,fmaxf(high.y-low.y,high.z-low.z));
        float scale=extent>0 ? 380.0f/extent : 1.0f;
        pod_glide_state state={0};
        state.p[GS_WIDTH]=WIDTH;state.p[GS_HEIGHT]=HEIGHT;
        state.p[GS_RIGHT]=WIDTH;state.p[GS_BOTTOM]=HEIGHT;
        state.p[GS_DEPTH_MODE]=1;state.p[GS_DEPTH_CMP]=1;state.p[GS_DEPTH_WRITE]=1;
        state.p[GS_COLOR_FUNC]=1;state.p[GS_ALPHA_SOURCE]=1;
        state.p[GS_SRC_RGB]=4;state.p[GS_SRC_ALPHA]=4;
        failed=pod_glide_gpu_clear(gpu,0xff17212bu)!=0;
        size_t count=faces ? faces : vertices;
        for (size_t i=0;!failed && i<count;i++) {
            pod_glide_vertex triangle[3];
            if (faces) {
                for (unsigned k=0;k<3;k++)
                    triangle[k]=project(points[triangles[i].index[k]],&center,scale,low.y,high.y);
                float shade=0.7f+0.3f*(float)(i%7)/6.0f;
                for (unsigned k=0;k<3;k++) {
                    triangle[k].r*=shade;triangle[k].g*=shade;triangle[k].b*=shade;
                }
            } else {
                triangle[0]=project(points[i],&center,scale,low.y,high.y);
                triangle[1]=triangle[2]=triangle[0];
                triangle[1].x+=1.2f;triangle[2].y+=1.2f;
            }
            failed=pod_glide_gpu_draw(gpu,&state,triangle,3,0)!=0;
        }
        if (!failed)failed=pod_glide_gpu_read(gpu,pixels,WIDTH*HEIGHT*4)!=0;
        if (!failed) {
            FILE *output=fopen(argv[2],"wb");
            if (!output)failed=1;
            else {
                failed=fprintf(output,"P6\n%d %d\n255\n",WIDTH,HEIGHT)<0;
                for (size_t i=0;!failed && i<WIDTH*HEIGHT;i++) {
                    uint8_t rgb[3]={pixels[i*4+2],pixels[i*4+1],pixels[i*4]};
                    failed=fwrite(rgb,1,3,output)!=3;
                }
                if(fclose(output))failed=1;
            }
        }
    }
    if (gpu)pod_glide_gpu_close(gpu);
    free(points);free(triangles);free(pixels);
    if (!failed)printf("Rendered %zu vertices, %zu original faces with POD Metal\n",vertices,faces);
    return failed ? 1 : 0;
}
