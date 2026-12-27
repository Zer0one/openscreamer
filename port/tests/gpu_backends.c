/* Actual device/context lifecycle and retained texture-version regression. */
#undef NDEBUG
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "common/glide/glide_gpu.h"
#include "engine/render_format.h"
static CGLContextObj host;
static void restored(void) { assert(CGLGetCurrentContext()==host); }
/* `constant`: the colour is the state's, as the games' own overlays give it; else the corners' */
static void overlapping_rally_writes(os_glide_gpu *g, int constant)
{
    /* Two consecutive translucent race fragments at (621,292) in the
     * software Voodoo. (5,4) has the same phase in the 4x4 dither matrix. */
    const unsigned rgb[] = {0xeeddcc, 0x857c72}, alpha[] = {89, 9};
    const uint16_t expected[] = {0xb531, 0xb511};
    uint32_t pixels[256] = {0};
    pixels[4*16+5] = os_rgb565(0x944d);
    os_glide_state s = {0};
    s.p[GS_WIDTH]=s.p[GS_HEIGHT]=s.p[GS_RIGHT]=s.p[GS_BOTTOM]=16;
    s.p[GS_COLOR_FUNC]=s.p[GS_ALPHA_SOURCE]=s.p[GS_SRC_RGB]=1;
    s.p[GS_DST_RGB]=5; s.p[GS_SRC_ALPHA]=4; s.f[GS_SST1_WRITE]=1;
    os_glide_vertex v[3]={{.x=0,.y=0,.q=1},{.x=16,.y=0,.q=1},{.x=0,.y=16,.q=1}};
    for (unsigned count=1; count<=2; ++count) {
        assert(!os_glide_gpu_write_buffer(g,1,pixels,sizeof pixels));
        for (unsigned i=0; i<count; ++i) {
            for (unsigned j=0; j<3; ++j) {
                v[j].r=rgb[i]>>16; v[j].g=(rgb[i]>>8)&255;
                v[j].b=rgb[i]&255; v[j].a=alpha[i];
            }
            if (constant) {
                s.p[GS_COLOR_LOCAL]=1; s.p[GS_ALPHA_SOURCE]=0;
                for (unsigned j=0; j<3; ++j) s.f[j]=(rgb[i]>>(16-8*j)&255)/255.f;
                s.f[3]=alpha[i]/255.f;
            }
            assert(!os_glide_gpu_draw(g,&s,v,3,0));
        }
        uint32_t out[256];
        assert(!os_glide_gpu_read(g,out,sizeof out));
        assert(os_pack565(out[4*16+5])==expected[count-1]);
    }
}
static void perspective_filter_boundary(os_glide_gpu *g)
{
    /* At this 32.32 S/W and reciprocal W, the original TMU computes
     * S=100.562708. Ideal division gives 100.562390, below the next
     * 1/16 filter weight. A repeating black/white pair isolates the bit. */
    const uint32_t texture[2]={0xff000000,0xffffffff};
    assert(!os_glide_gpu_texture(g,0,2,1,1,texture,sizeof texture));
    os_glide_state s={0};
    s.p[GS_WIDTH]=s.p[GS_HEIGHT]=s.p[GS_RIGHT]=s.p[GS_BOTTOM]=16;
    s.p[GS_TEXTURE]=s.p[GS_MIN_FILTER]=s.p[GS_MAG_FILTER]=1;
    s.p[GS_TEX_FUNC]=1; s.p[GS_COLOR_FUNC]=3;
    s.p[GS_COLOR_FACTOR]=8; s.p[GS_COLOR_OTHER]=1;
    s.p[GS_SRC_RGB]=s.p[GS_SRC_ALPHA]=4; s.p[GS_ALPHA_SOURCE]=2;
    s.f[4]=0.5f; s.f[5]=1.f; s.f[GS_SST1_WRITE]=1.f;
    os_glide_vertex vertices[3]={{.x=0,.y=0},{.x=16,.y=0},{.x=0,.y=16}};
    for (unsigned i=0; i<3; ++i) {
        vertices[i].q=332019.f * 0x1p-32f;
        vertices[i].sow=33388624.f * 0x1p-32f;
    }
    assert(!os_glide_gpu_clear(g,0xff000000));
    assert(!os_glide_gpu_draw(g,&s,vertices,3,0));
    uint32_t out[256];
    assert(!os_glide_gpu_read(g,out,sizeof out));
    assert(os_pack565(out[0])==0x0861);
}
/* Same-object painter layers must not lose to their own reflection depth.
 * Other objects must still occlude, including after an owner changes. */
static void owned_layers(os_glide_gpu *g)
{
    os_glide_state s={0};uint32_t out[256];
    s.p[GS_WIDTH]=s.p[GS_HEIGHT]=s.p[GS_RIGHT]=s.p[GS_BOTTOM]=16;
    s.p[GS_DEPTH_MODE]=s.p[GS_DEPTH_WRITE]=1;s.p[GS_DEPTH_CMP]=6;
    s.p[GS_COLOR_FUNC]=1;s.p[GS_ALPHA_SOURCE]=1;
    s.p[GS_SRC_RGB]=s.p[GS_SRC_ALPHA]=4;
    os_glide_vertex v[3]={{.x=0,.y=0,.q=1},{.x=16,.y=0,.q=1},{.x=0,.y=16,.q=1}};
    for(unsigned repeat=0;repeat<2;repeat++){
        assert(!os_glide_gpu_clear_depth(g,0xff000000,0));
        const unsigned owner[]={1,1,2,0,1};
        const float depth[]={.6f,.4f,.3f,.8f,.5f};
        const uint32_t colour[]={0xffff0000,0xff00ff00,0xff0000ff,0xffffff00,0xff0000ff};
        const uint32_t expected[]={0xffff0000,0xff00ff00,0xff00ff00,0xffffff00,0xffffff00};
        for(unsigned i=0;i<5;i++){
            s.f[GS_SURFACE_OWNER]=(float)owner[i];
            for(unsigned k=0;k<3;k++){v[k].ooz=depth[i]*65535;v[k].r=colour[i]>>16&255;v[k].g=colour[i]>>8&255;v[k].b=colour[i]&255;v[k].a=255;}
            assert(!os_glide_gpu_draw(g,&s,v,3,0));
            assert(!os_glide_gpu_read(g,out,sizeof out));assert(out[4*16+5]==expected[i]);
        }
        /* On the same owner, alpha must apply once despite the two stencil passes. */
        assert(!os_glide_gpu_clear_depth(g,0xff000000,0));s.f[GS_SURFACE_OWNER]=1;
        s.p[GS_SRC_RGB]=4;s.p[GS_DST_RGB]=0;
        for(unsigned k=0;k<3;k++){v[k].ooz=.6f*65535;v[k].r=255;v[k].g=v[k].b=0;v[k].a=255;}
        assert(!os_glide_gpu_draw(g,&s,v,3,0));
        s.p[GS_SRC_RGB]=1;s.p[GS_DST_RGB]=5;s.p[GS_DEPTH_WRITE]=0;
        for(unsigned k=0;k<3;k++){v[k].ooz=.4f*65535;v[k].r=0;v[k].b=255;v[k].a=128;}
        assert(!os_glide_gpu_draw(g,&s,v,3,0));assert(!os_glide_gpu_read(g,out,sizeof out));
        unsigned c=out[4*16+5];assert((c>>16&255)>=126 && (c>>16&255)<=128 && (c&255)>=127 && (c&255)<=129);
        s.p[GS_SRC_RGB]=4;s.p[GS_DST_RGB]=0;s.p[GS_DEPTH_WRITE]=1;
    }
}
static void owned_rgb565_batch(os_glide_gpu *g)
{
    uint32_t images[2][256];
    for(unsigned owned=0;owned<2;owned++){
        os_glide_state s={0};s.p[GS_WIDTH]=s.p[GS_HEIGHT]=s.p[GS_RIGHT]=s.p[GS_BOTTOM]=16;
        s.p[GS_COLOR_FUNC]=s.p[GS_ALPHA_SOURCE]=1;s.p[GS_SRC_RGB]=s.p[GS_SRC_ALPHA]=4;
        s.p[GS_DEPTH_MODE]=owned;s.p[GS_DEPTH_WRITE]=1;s.p[GS_DEPTH_CMP]=6;
        s.f[GS_SURFACE_OWNER]=(float)owned;s.f[GS_SST1_WRITE]=1;
        os_glide_vertex v[6]={{.x=0,.y=0,.q=1},{.x=16,.y=0,.q=1},{.x=0,.y=16,.q=1}};
        for(unsigned i=0;i<3;i++){v[i].r=255;v[i].a=255;v[i].ooz=.6f*65535;}
        assert(!os_glide_gpu_clear_depth(g,0xff000000,0));
        assert(!os_glide_gpu_draw(g,&s,v,3,0));
        memcpy(v+3,v,3*sizeof *v);
        for(unsigned i=0;i<6;i++){v[i].r=0;v[i].a=128;v[i].g=i>=3?255:0;v[i].b=i<3?255:0;v[i].ooz=(i<3?.4f:.2f)*65535;}
        s.p[GS_SRC_RGB]=1;s.p[GS_DST_RGB]=5;s.p[GS_DEPTH_WRITE]=0;
        assert(!os_glide_gpu_draw(g,&s,v,6,0));
        assert(!os_glide_gpu_read(g,images[owned],sizeof images[owned]));
    }
    assert(!memcmp(images[0],images[1],sizeof images[0]));
}
static void check(int backend) {
    char error[512];
    os_glide_gpu *g=os_glide_gpu_open_backend(backend,16,16,error,sizeof error);
    if(!g){fprintf(stderr,"%s: %s\n",os_gpu_backend_name(backend),error);assert(g);}
    restored();
    owned_layers(g); restored();
    owned_rgb565_batch(g); restored();
    overlapping_rally_writes(g,0); overlapping_rally_writes(g,1); restored();
    perspective_filter_boundary(g); restored();
    uint32_t input[256],output[256];
    for(unsigned i=0;i<256;i++)input[i]=0xff000000|i*0x010101;
    assert(!os_glide_gpu_write_buffer(g,1,input,sizeof input));restored();
    assert(!os_glide_gpu_read(g,output,sizeof output));assert(!memcmp(input,output,sizeof input));restored();
    assert(!os_glide_gpu_swap(g));
    assert(!os_glide_gpu_read_buffer(g,0,output,sizeof output));assert(!memcmp(input,output,sizeof input));
    assert(os_glide_gpu_read_buffer(g,2,output,sizeof output)==-1);
    assert(os_glide_gpu_texture(g,128,1,1,1,input,4)==-1);
    assert(os_glide_gpu_texture(g,0,1,1,2,input,4)==-1);
    uint32_t red=0xffff0000,green=0xff00ff00;
    assert(!os_glide_gpu_texture(g,0,1,1,1,&red,4));
    os_glide_state s={0};
    s.p[GS_WIDTH]=s.p[GS_HEIGHT]=s.p[GS_RIGHT]=s.p[GS_BOTTOM]=16;
    s.p[GS_COLOR_FUNC]=3;s.p[GS_COLOR_FACTOR]=8;s.p[GS_COLOR_OTHER]=1;
    s.p[GS_TEX_FUNC]=1;s.p[GS_TEXTURE]=1;
    s.p[GS_SRC_RGB]=s.p[GS_SRC_ALPHA]=4;
    s.f[3]=s.f[4]=s.f[5]=1;
    os_glide_vertex v[3]={{.x=0,.y=0,.q=1},{.x=16,.y=0,.q=1},{.x=0,.y=16,.q=1}};
    assert(!os_glide_gpu_defer_begin(g));
    assert(os_glide_gpu_clear(g,0)==-1);
    assert(os_glide_gpu_read(g,output,sizeof output)==-1);
    assert(!os_glide_gpu_draw(g,&s,v,3,0));restored();
    assert(!os_glide_gpu_texture(g,0,1,1,1,&green,4));restored();
    assert(os_glide_gpu_defer_submit(g,input,1)==-1); // capture remains open
    assert(!os_glide_gpu_defer_submit(g,input,sizeof input));restored();
    assert(!os_glide_gpu_read(g,output,sizeof output));
    assert(output[2*16+2]==red && output[15*16+15]==input[255]);
    assert(!os_glide_gpu_draw(g,&s,v,3,0));
    assert(!os_glide_gpu_read(g,output,sizeof output));
    assert(output[2*16+2]==green);

    const uint32_t corners[]={0xff1a8091,0x601ee212,0xffd92aa2,0x208e29fc};
    assert(!os_glide_gpu_texture(g,0,2,2,1,corners,sizeof corners));
    s.p[GS_MIN_FILTER]=s.p[GS_MAG_FILTER]=1;
    s.p[GS_ALPHA_SOURCE]=2;
    for(int i=0;i<3;i++){v[i].sow=.4f;v[i].tow=.575f;}
    assert(!os_glide_gpu_draw(g,&s,v,3,0));
    assert(!os_glide_gpu_read(g,output,sizeof output));
    /* Voodoo1 weights 4/16 and 10/16, with truncation after each axis. */
    assert(output[2*16+2]==0xcd85529du);

    assert(!os_glide_gpu_defer_begin(g));assert(!os_glide_gpu_defer_cancel(g));
    assert(!os_glide_gpu_defer_begin(g)); // close is valid with open capture
    assert(!os_glide_gpu_draw(g,&s,v,3,0));
    os_glide_gpu_close(g);restored();
}
/* The card on the CPU answers what the games ask of it (glide_soft.c): the same pixels where they do. */
static void check_software(void) {
    char error[512];
    uint32_t input[256],output[256];
    os_glide_gpu *g=os_glide_gpu_open_backend(OS_BACKEND_CPU,16,16,error,sizeof error);
    assert(g);
    overlapping_rally_writes(g,1);
    perspective_filter_boundary(g);
    for(unsigned i=0;i<256;i++)input[i]=0xff000000|i*0x010101;
    assert(!os_glide_gpu_write_buffer(g,1,input,sizeof input));
    assert(!os_glide_gpu_read(g,output,sizeof output));
    for(unsigned i=0;i<256;i++)assert(os_pack565(output[i])==os_pack565(input[i]));
    assert(os_glide_gpu_texture(g,128,1,1,1,input,4)==-1);
    os_glide_gpu_close(g);restored();
}
#if OS_GPU_VULKAN
#include "vk_device.h"
/* the host of glide_vulkan.c: a device of this check's own */
static struct { vk_device made; os_vk vk; } card;
void *os_vk_open(char *error,size_t n) {
    const char *missing="";
    if(!vk_device_make(&card.made)){snprintf(error,n,"no Vulkan");return NULL;}
    card.vk=(os_vk){.gpu=card.made.gpu,.device=card.made.device,.queue=card.made.queue,.family=card.made.family};
    if(!os_vk_load(&card.vk,card.made.instance,card.made.of_instance,card.made.of_device,&missing)){snprintf(error,n,"no %s",missing);return NULL;}
    return &card;
}
void os_vk_close(void *context){(void)context;vk_device_end(&card.made);}
const os_vk *os_vk_take(void *context){(void)context;return &card.vk;}
VkResult os_vk_submit(void *context,const VkSubmitInfo *work,VkFence done){(void)context;return card.vk.QueueSubmit(card.vk.queue,1,work,done);}
#endif
int main(void) {
#if OS_GPU_VULKAN
    vk_device there;
    if(!vk_device_make(&there)){puts("SKIP: no Vulkan on this computer");return 77;}
    vk_device_end(&there);
#endif
    CGLPixelFormatAttribute attrs[]={kCGLPFAOpenGLProfile,(CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core,kCGLPFAAccelerated,(CGLPixelFormatAttribute)0};
    CGLPixelFormatObj pf=NULL;GLint np=0;
    assert(CGLChoosePixelFormat(attrs,&pf,&np)==kCGLNoError && pf);
    assert(CGLCreateContext(pf,NULL,&host)==kCGLNoError);CGLDestroyPixelFormat(pf);
    assert(CGLSetCurrentContext(host)==kCGLNoError);
    for(int i=0;i<3;i++){check(OS_BACKEND_METAL);check(OS_BACKEND_OPENGL);check_software();}
#if OS_GPU_VULKAN
    for(int i=0;i<3;i++)check(OS_BACKEND_VULKAN);
    puts("PASS Vulkan: the same");
#endif
    CGLSetCurrentContext(NULL);CGLDestroyContext(host);
    puts("PASS Metal/OpenGL and the CPU card: orientation, front/back, retained textures, invalid inputs, capture/cancel/close, 6 context lifecycles and host context restoration");
    return 0;
}
