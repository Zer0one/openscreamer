/* Exercise the real software rasterizer without game assets or a window.
 * tools/verify_software_materials.py compiles this at the end of the filler's own file. */
int main(void)
{
    static uint8_t pixels[65536];
    static material m;
    FB_W=320;FB_H=g_vh=200;g_env_mat=-1;
    fb=calloc(320*200,sizeof *fb);zb=calloc(320*200,sizeof *zb);
    idb=malloc(320*200*sizeof *idb);
    m.type=256;m.highcolor=1;m.levels=1;m.frame[0]=pixels;m.frame_avail[0]=sizeof pixels;
    tri_job j={.ax=0,.ay=0,.bx=8,.by=0,.cx=0,.cy=8,.ia=1,.ib=1,.ic=1,
        .m=&m,.id=0,.flat=-1,.zbias=1};
    const unsigned indices[]={0,1,239,240,255};
    const uint16_t expected[]={0x001f,0xf800,0xf800,0x780f,0x780f};
    for(unsigned k=0;k<sizeof indices/sizeof *indices;k++) {
        memset(pixels,indices[k],sizeof pixels);m.palette[indices[k]]=0xf800;
        os_pixels_fill(fb,os_pixel565(0x001f),320*200);
        memset(zb,0,320*200*sizeof *zb);memset(idb,0xff,320*200*sizeof *idb);
        raster_job(&j,ROWS_ALL,1);
        unsigned at=321;
        if(fb[at]!=os_pixel565(expected[k])) {
            fprintf(stderr,"routine 256 index %u: got %05x expected %05x\n",
                indices[k],(unsigned)fb[at],(unsigned)os_pixel565(expected[k]));return 1;
        }
        if((indices[k]==0 || indices[k]>=240) && (zb[at]!=0 || idb[at]!=-1))return 2;
    }
    /* Distinct quantizer entries make the order of blending and fog observable. */
    g_dpt[0xf800] = 1;
    g_dpt[0x780f] = 2;
    g_dpt[65536 + 512 + 2] = 0xe0;
    g_dpt[65536 + 512 + 3] = 0x07;
    g_dpt[65536 + 512 + 4] = 0x1f;
    g_dpt[65536 + 512 + 5] = 0xf8;
    j.fade = g_dpt + 256;
    for (unsigned k = 0; k < sizeof indices / sizeof *indices; ++k) {
        unsigned idx = indices[k];
        uint16_t want = idx == 0 ? 0x001f : idx >= 240 ? 0xf81f : 0x07e0;
        memset(pixels, idx, sizeof pixels);
        os_pixels_fill(fb, os_pixel565(0x001f), 320 * 200);
        memset(zb, 0, 320 * 200 * sizeof *zb);
        memset(idb, 0xff, 320 * 200 * sizeof *idb);
        raster_job(&j, ROWS_ALL, 1);
        if (fb[321] != os_pixel565(want)) {
            fprintf(stderr, "depth palette, index %u: got %05x expected %05x\n",
                    idx, (unsigned)fb[321], (unsigned)os_pixel565(want));
            return 4;
        }
    }
    j.fade = NULL;
    /* Slightly farther glass must cover its own underlay, never another car
     * or scenery. The opaque texels in that same material remain depth-tested. */
    j.ia=j.ib=j.ic=.99f;
    const struct {int index,owner,layered;uint16_t colour;} cases[]={
        {240,0,1,0x780f},{255,0,1,0x780f},{240,1,1,0x001f},
        {240,0,0,0x001f},{239,0,1,0x001f},{0,0,1,0x001f}};
    for(unsigned k=0;k<sizeof cases/sizeof *cases;k++) {
        memset(pixels,cases[k].index,sizeof pixels);m.palette[cases[k].index]=0xf800;
        g_obj_painter[0].layered=cases[k].layered;
        os_pixels_fill(fb,os_pixel565(0x001f),320*200);
        for(int i=0;i<320*200;i++){zb[i]=1;idb[i]=(int16_t)cases[k].owner;}
        raster_job(&j,ROWS_ALL,1);
        if(fb[321]!=os_pixel565(cases[k].colour) || zb[321]!=1 || idb[321]!=cases[k].owner) {
            fprintf(stderr,"glass ownership case %u: got %05x expected %05x\n",
                k,(unsigned)fb[321],(unsigned)os_pixel565(cases[k].colour));return 3;
        }
    }
    puts("PASS: RGB565 transparency, glass ownership and foreign-object occlusion");
    return 0;
}
