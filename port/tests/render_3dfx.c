#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "common/glide/render_3dfx.h"
#include "common/glide/glide_material.h"
#include "engine/render_format.h"

/* Replay the observed back buffer through the real renderer and compare the
 * entire GPU result, including the uncovered last column. */
static int compare_menu_shade(int backend, const char *before, const char *after)
{
    enum { pixels = 640 * 480 };
    static uint16_t source[pixels], expected[pixels];
    static uint32_t frame[pixels];
    FILE *input = fopen(before, "rb"), *reference = fopen(after, "rb");
    assert(input && reference);
    assert(fread(source, sizeof *source, pixels, input) == pixels);
    assert(fread(expected, sizeof *expected, pixels, reference) == pixels);
    assert(fgetc(input) == EOF && fgetc(reference) == EOF);
    fclose(input);
    fclose(reference);
    char error[512];
    os_3dfx *r = os_3dfx_open_backend(backend, 640, 480, error, sizeof error);
    if (!r) { fprintf(stderr, "%s\n", error); return 77; }
    for (unsigned i = 0; i < pixels; i++) frame[i] = os_rgb565(source[i]);
    assert(os_3dfx_profile(r, OS_3DFX_PROFILE_RALLY) == 0);
    assert(os_3dfx_begin(r, frame, sizeof frame) == 0);
    assert(os_3dfx_rally_menu_shade(r) == 0);
    assert(os_3dfx_end(r, frame, sizeof frame) == 0);
    os_3dfx_close(r);
    for (unsigned i = 0; i < pixels; i++) assert(os_pack565(frame[i]) == expected[i]);
    return 0;
}

/* The port's own profile, from before the games' converters: Metal and OpenGL have it.  The card
 * in software (glide_soft.c) refuses it: no game's 3Dfx picture is made with it. */
static void generic_profile(os_3dfx *r, uint32_t frame[1024], os_3dfx_vertex v[3], uint8_t index[1],
                            uint16_t palette[256], uint32_t targets[112], float amounts[112])
{
    const size_t bytes = 1024 * sizeof *frame;
    unsigned c;
    os_3dfx_material m = {.width=1,.height=1,.type=128,.flat_rgb=0xffff0000};
    assert(os_3dfx_begin(r, frame, bytes) == 0);
    assert(os_3dfx_draw(r, &m, v, 0, 0, 0) == 0);
    assert(os_3dfx_end(r, frame, bytes) == 0);
    assert(frame[4*32+4] == 0xffff0000 && frame[31*32+31] == 0xff0000ff);
    /* A key-colour texel must leave the existing frame untouched, including
     * across a new frame; no software polygon fallback is linked here. */
    m.type=64; m.indices=index; m.bytes=1; m.palette=palette;
    assert(os_3dfx_begin(r, frame, bytes) == 0);
    assert(os_3dfx_draw(r, &m, v, 0, 0, 0) == 0);
    assert(os_3dfx_end(r, frame, bytes) == 0);
    assert(frame[4*32+4] == 0xffff0000);
    /* Per-pixel depth fog operates on the native reciprocal-depth stream. */
    m.indices=NULL; m.type=128;
    assert(os_3dfx_begin(r, frame, bytes) == 0);
    assert(os_3dfx_draw(r, &m, v, 0, 50, 0xff00ff00) == 0);
    assert(os_3dfx_end(r, frame, bytes) == 0);
    assert(frame[4*32+4] == 0xff00ff00);
    for (unsigned i = 0; i < 1024; ++i) frame[i] = 0xff202020;
    index[0] = 63; amounts[63] = 1; targets[63] = 0xffffffff;
    m.indices=index; m.type=288; m.blend_to=targets; m.blend_amount=amounts;
    assert(os_3dfx_begin(r, frame, bytes) == 0);
    assert(os_3dfx_draw(r, &m, v, 0, 0, 0) == 0);
    assert(os_3dfx_end(r, frame, bytes) == 0);
    assert(frame[4*32+4] == 0xff404040);
    /* Changing an existing texture's contents uses its explicit revision. */
    index[0] = 15; amounts[15] = 1; ++m.revision;
    assert(os_3dfx_begin(r, frame, bytes) == 0);
    assert(os_3dfx_draw(r, &m, v, 0, 0, 0) == 0);
    assert(os_3dfx_end(r, frame, bytes) == 0);
    assert(frame[4*32+4] == 0xff000000);
    /* High-colour window texels 240..255 are half-transparent; index 0
     * remains transparent, and ordinary texels in the same face are opaque. */
    for (unsigned i = 0; i < 1024; ++i) frame[i] = 0xff0000ff;
    m.type=256; m.blend_to=NULL; m.blend_amount=NULL; index[0]=0; ++m.revision;
    assert(os_3dfx_begin(r, frame, bytes) == 0);
    assert(os_3dfx_draw(r, &m, v, 0, 0, 0) == 0);
    assert(os_3dfx_end(r, frame, bytes) == 0);
    assert(frame[4*32+4] == 0xff0000ff);
    index[0]=240; palette[240]=0xf800; ++m.revision;
    assert(os_3dfx_begin(r, frame, bytes) == 0);
    assert(os_3dfx_draw(r, &m, v, 0, 0, 0) == 0);
    assert(os_3dfx_end(r, frame, bytes) == 0);
    c=frame[4*32+4];
    assert((c>>16&255)>=127 && (c>>16&255)<=128 && (c&255)>=127 && (c&255)<=128);
    index[0]=1; palette[1]=0x07e0; ++m.revision;
    assert(os_3dfx_begin(r, frame, bytes) == 0);
    assert(os_3dfx_draw(r, &m, v, 0, 0, 0) == 0);
    assert(os_3dfx_end(r, frame, bytes) == 0);
    assert(frame[4*32+4] == 0xff00ff00);
    /* Type 224 is a fixed half blend for nonzero local-palette texels. */
    for (unsigned i=0;i<1024;++i) frame[i]=0xff0000ff;
    m.type=224; index[0]=240; ++m.revision;
    assert(os_3dfx_begin(r, frame, bytes) == 0);
    assert(os_3dfx_draw(r, &m, v, 0, 0, 0) == 0);
    assert(os_3dfx_end(r, frame, bytes) == 0);
    c=frame[4*32+4];
    assert((c>>16&255)>=127 && (c>>16&255)<=128 && (c&255)>=127 && (c&255)<=128);
    /* Type 288's upper indices are literal colours, not strength rows. */
    m.type=288; m.blend_to=targets; m.blend_amount=amounts;
    index[0]=80; palette[80]=0x07e0; ++m.revision;
    assert(os_3dfx_begin(r, frame, bytes) == 0);
    assert(os_3dfx_draw(r, &m, v, 0, 0, 0) == 0);
    assert(os_3dfx_end(r, frame, bytes) == 0);
    assert(frame[4*32+4] == 0xff00ff00);
    /* Bilinear sampling belongs to the original TMU, unlike a second filter
     * over the completed framebuffer. Do not fix softness by disabling it. */
    uint8_t checker[512] = {0};
    checker[0]=checker[256]=1; checker[1]=checker[257]=2;
    palette[1]=0xf800; palette[2]=0x001f;
    m.type=16; m.width=m.height=2; m.indices=checker; m.bytes=sizeof checker; ++m.revision;
    for (unsigned i=0;i<3;++i) { v[i].u=1.0f; v[i].v=0.5f; }
    assert(os_3dfx_begin(r, frame, bytes) == 0);
    assert(os_3dfx_draw(r, &m, v, 0, 0, 0) == 0);
    assert(os_3dfx_end(r, frame, bytes) == 0);
    c=frame[4*32+4];
    assert((c>>16&255)>=127 && (c>>16&255)<=128 && (c&255)>=127 && (c&255)<=128);
    assert((c>>8&255)==0);
    /* A native scene must retain the nearer opaque triangle when a road
     * tile with a misleading object anchor is submitted afterwards. */
    assert(os_3dfx_scene_depth(r,1)==0);
    for(unsigned i=0;i<1024;i++)frame[i]=0xff000000;
    m=(os_3dfx_material){.width=1,.height=1,.type=128,.flat_rgb=0xffff0000};
    for(unsigned i=0;i<3;i++)v[i].reciprocal_z=.01f;
    assert(os_3dfx_begin(r,frame,bytes)==0);
    assert(os_3dfx_draw(r,&m,v,0,0,0)==0);
    m.flat_rgb=0xff0000ff;for(unsigned i=0;i<3;i++)v[i].reciprocal_z=.005f;
    assert(os_3dfx_draw(r,&m,v,0,0,0)==0);
    assert(os_3dfx_end(r,frame,bytes)==0);
    assert(frame[4*32+4]==0xffff0000);
    assert(os_3dfx_scene_depth(r,0)==0);
}

int main(int argc,char **argv)
{
    char error[512];
    int backend=argc>1&&!strcmp(argv[1],"opengl")?OS_BACKEND_OPENGL:argc>1&&!strcmp(argv[1],"cpu")?OS_BACKEND_CPU:OS_BACKEND_METAL;
    if(argc==5 && !strcmp(argv[2],"--menu-shade"))return compare_menu_shade(backend,argv[3],argv[4]);
    os_3dfx *r = os_3dfx_open_backend(backend,32,32,error,sizeof error);
    if (!r) { fprintf(stderr, "%s\n", error); return 77; }
    uint32_t frame[1024];
    for (unsigned i = 0; i < 1024; ++i) frame[i] = 0xff0000ff;
    os_3dfx_vertex v[3] = {{0,0,0.01f,0,0},{32,0,0.01f,0,0},{0,32,0.01f,0,0}};
    uint8_t index[1] = {0}; uint16_t palette[256] = {0};
    uint32_t targets[112] = {0}; float amounts[112] = {0};
    unsigned c;
    if (backend != OS_BACKEND_CPU) generic_profile(r, frame, v, index, palette, targets, amounts);
    index[0]=15; amounts[15]=amounts[63]=1; targets[63]=0xffffffff;
    for (unsigned i=0;i<3;++i) { v[i].u=1.0f; v[i].v=0.5f; }
    /* The Rally profile must use the original converter/state service, even
     * when this same context previously cached the software-style material. */
    assert(os_3dfx_profile(r,OS_3DFX_PROFILE_RALLY)==0);
    os_3dfx_material m={.type=256,.width=1,.height=1,.indices=index,.bytes=1,.palette=palette};
    index[0]=240;palette[240]=0xf800;
    for(unsigned i=0;i<1024;i++)frame[i]=0xff0000ff;
    assert(os_3dfx_begin(r,frame,sizeof frame)==0);
    assert(os_3dfx_profile(r,OS_3DFX_PROFILE_GENERIC)==-1);
    assert(os_3dfx_draw(r,&m,v,0,0,0)==0);
    assert(os_3dfx_end(r,frame,sizeof frame)==0);
    /* DOSBox-X RGB565 write at dither phase (0,0), alpha 102 over blue. */
    c=frame[4*32+4];assert((c&0xffffff)==0x600090);
    /* Reciprocal W=2^-12 selects original fog slot 48 with no fraction. */
    uint8_t fog_table[64];assert(glide_fog_table(fog_table,-25000,0));
    m=(os_3dfx_material){.type=128,.width=1,.height=1,.flat_rgb=0xffff0000};
    for(unsigned i=0;i<3;i++)v[i].reciprocal_z=1.f/4096;
    assert(os_3dfx_begin(r,frame,sizeof frame)==0);
    assert(os_3dfx_draw(r,&m,v,0,25000,0xff00ff00)==0);
    assert(os_3dfx_end(r,frame,sizeof frame)==0);
    c=frame[4*32+4];int green=(c>>8&255),expected=(fog_table[48]+1)*255/256;
    assert(green == (((expected*4 - (expected>>4) + (expected>>6)) >> 4) << 2));
    assert((c&255)==0 && (c>>16&255)<248);
    /* Repeating the same range after setting the live colour keeps its table.
     * Moving the near limit makes the original read the now-green register. */
    uint32_t first_fog_pixel=c;
    assert(os_3dfx_begin(r,frame,sizeof frame)==0);
    assert(os_3dfx_draw(r,&m,v,0,25000,0xff00ff00)==0);
    assert(os_3dfx_end(r,frame,sizeof frame)==0 && frame[4*32+4]==first_fog_pixel);
    assert(os_3dfx_begin(r,frame,sizeof frame)==0);
    assert(os_3dfx_draw(r,&m,v,1,25000,0xff00ff00)==0);
    assert(os_3dfx_end(r,frame,sizeof frame)==0);
    assert((frame[4*32+4]&0xff00)>(first_fog_pixel&0xff00));
    /* DOSBox-X SST-1 at the first fog slot, opaque RGB 168/156/48.
     * With a black target, even the smallest factor subtracts one from
     * each positive channel. Nearest-rounded interpolation leaves blue at 48. */
    m.flat_rgb=0xffa89c30;
    for(unsigned i=0;i<3;i++)v[i].reciprocal_z=1.f/24;
    assert(os_3dfx_begin(r,frame,sizeof frame)==0);
    assert(os_3dfx_draw(r,&m,v,0,35000,0xff000000)==0);
    assert(os_3dfx_end(r,frame,sizeof frame)==0);
    assert((frame[4*32+4]&0xffffff)==0xa09828);
    assert(os_3dfx_profile(r,OS_3DFX_PROFILE_S2)==0);
    m=(os_3dfx_material){.type=224,.width=1,.height=1,.indices=index,.bytes=1,.palette=palette};
    index[0]=1;palette[1]=0x4000;
    for(unsigned i=0;i<1024;i++)frame[i]=0xff202020;
    assert(os_3dfx_begin(r,frame,sizeof frame)==0);
    assert(os_3dfx_draw(r,&m,v,0,0,0)==0);
    assert(os_3dfx_end(r,frame,sizeof frame)==0);
    /* RGB565 red 8 expands to 66. Type 224 adds destination * source. */
    assert((frame[4*32+4]&0xffffff)==0x480000);
    index[0]=0;++m.revision;
    assert(os_3dfx_begin(r,frame,sizeof frame)==0);
    assert(os_3dfx_draw(r,&m,v,0,0,0)==0);
    assert(os_3dfx_end(r,frame,sizeof frame)==0);
    assert((frame[4*32+4]&0xffffff)==0x480000);
    m.type=256;index[0]=240;++m.revision;
    for(unsigned i=0;i<1024;i++)frame[i]=0xff0000ff;
    assert(os_3dfx_begin(r,frame,sizeof frame)==0);
    assert(os_3dfx_draw(r,&m,v,0,0,0)==0);
    assert(os_3dfx_end(r,frame,sizeof frame)==0);
    assert((frame[4*32+4]&0xffffff)==0x600090);
    m.type=288;m.blend_to=targets;m.blend_amount=amounts;
    targets[17]=0xff880000;index[0]=31;++m.revision;
    assert(os_3dfx_begin(r,frame,sizeof frame)==0);
    assert(os_3dfx_draw(r,&m,v,0,0,0)==0);
    assert(os_3dfx_end(r,frame,sizeof frame)==0);
    assert((frame[4*32+4]&0xffffff)==0x800000);
    /* Fog acts on ordinary smoke but the glow blend bypasses it. */
    for(unsigned i=0;i<3;i++)v[i].reciprocal_z=1.f/65536;
    assert(os_3dfx_begin(r,frame,sizeof frame)==0);
    assert(os_3dfx_draw(r,&m,v,0,15000,0xffb8b8b8)==0);
    assert(os_3dfx_end(r,frame,sizeof frame)==0);
    c=frame[4*32+4];
    assert((c&0xffffff)==0xb0b4b0);
    index[0]=63;++m.revision;
    for(unsigned i=0;i<1024;i++)frame[i]=0xff202020;
    assert(os_3dfx_begin(r,frame,sizeof frame)==0);
    assert(os_3dfx_draw(r,&m,v,0,15000,0xffb8b8b8)==0);
    assert(os_3dfx_end(r,frame,sizeof frame)==0);
    c=frame[4*32+4];assert((c&0xffffff)==0x484448);
    os_3dfx_close(r);
    puts("PASS the card: background, triangles, keyed transparency, frame reset, fog, readback and close");
    return 0;
}
