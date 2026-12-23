/* ANSI USER32 display services for the 32-bit GOG GL executable. */
#include <stdio.h>
#include <string.h>
#include "win32hle.h"

enum {
    DM_SIZE=36, DM_FIELDS=40, DM_BPP=104, DM_WIDTH=108, DM_HEIGHT=112,
    DM_FLAGS=116, DM_HZ=120, DISPLAY_PREFIX=124, GAME_DEVMODE_SIZE=148,
    BPP_FIELD=0x40000, WIDTH_FIELD=0x80000, HEIGHT_FIELD=0x100000,
    FLAGS_FIELD=0x200000, HZ_FIELD=0x400000,
    MODE_FIELDS=BPP_FIELD|WIDTH_FIELD|HEIGHT_FIELD|FLAGS_FIELD|HZ_FIELD
};
typedef struct { int width,height,bpp; } Mode;
static int dimensions[HLE_DD_MAX_MODES][2];
static int count;
static const int depths[]={8,16,32}; /* Same virtual adapter as POD DirectDraw. */
static Mode desktop,current;

static void cache_modes(void)
{
    int w=0,h=0;
    hle_screen_desktop(&w,&h);
    count=hle_dd_modes(w,h,dimensions);
    if (!desktop.width) {
        hle_dd_mode(&desktop.width,&desktop.height,&desktop.bpp);
        current=desktop;
    }
}

static void enum_display(void)
{
    uint32_t index=A32(1), p=A32(2);
    if (A32(0) || !p) RET(0,3);
    if (!count || index==0) cache_modes();
    Mode m;
    if (index==UINT32_MAX) m=current;
    else if (index==UINT32_MAX-1) m=desktop;
    else {
        if (index >= (uint32_t)count*3) RET(0,3);
        m=(Mode){dimensions[index%count][0],dimensions[index%count][1],depths[index/count]};
    }
    /* Both original callers reserve 0x94 bytes and omit dmSize on entry.
     * Only write the defined prefix through dmDisplayFrequency. */
    uint16_t size=MEM16(p+DM_SIZE);
    if (g_cur_func==S4X4_DISPLAY_ENUM || g_cur_func==S4X4_DISPLAY_SELECT) size=GAME_DEVMODE_SIZE;
    else if (size<DISPLAY_PREFIX) RET(0,3);
    memset(hle_ptr(p),0,DISPLAY_PREFIX);
    memcpy(hle_ptr(p),"DISPLAY",7);
    MEM16(p+32)=0x0401;
    MEM16(p+DM_SIZE)=size;
    MEM32(p+DM_FIELDS)=MODE_FIELDS;
    MEM32(p+DM_BPP)=m.bpp;
    MEM32(p+DM_WIDTH)=m.width;
    MEM32(p+DM_HEIGHT)=m.height;
    MEM32(p+DM_HZ)=60;
    RET(1,3);
}

static void notify_display_change(void)
{
    uint32_t args=A32(1);
    hle_send(A32(0),0x7e,MEM32(args),MEM32(args+4)); /* WM_DISPLAYCHANGE */
    RET(1,2);
}

static void change_display(void)
{
    uint32_t p=A32(0), flags=A32(1);
    if (flags & ~(2u|4u)) RET(-4,2); /* CDS_TEST and CDS_FULLSCREEN */
    if (!count) cache_modes();
    Mode m=desktop;
    if (p) {
        if (MEM16(p+DM_SIZE)<DISPLAY_PREFIX) RET(-5,2);
        uint32_t fields=MEM32(p+DM_FIELDS);
        if (fields & ~MODE_FIELDS) RET(-5,2);
        m=current;
        if (fields&BPP_FIELD) m.bpp=MEM32(p+DM_BPP);
        if (fields&WIDTH_FIELD) m.width=MEM32(p+DM_WIDTH);
        if (fields&HEIGHT_FIELD) m.height=MEM32(p+DM_HEIGHT);
        if ((fields&FLAGS_FIELD) && MEM32(p+DM_FLAGS)) RET(-2,2);
        if ((fields&HZ_FIELD) && MEM32(p+DM_HZ)>1 && MEM32(p+DM_HZ)!=60) RET(-2,2);
        if (m.bpp!=8 && m.bpp!=16 && m.bpp!=32) RET(-2,2);
        int i=0;
        while (i<count && (dimensions[i][0]!=m.width || dimensions[i][1]!=m.height)) ++i;
        if (i==count) RET(-2,2);
    }
    if (!(flags&2)) {
        int changed=m.width!=current.width || m.height!=current.height || m.bpp!=current.bpp;
        current=m;
        if (changed) {
            hle_set_screen_size(m.width,m.height);
            uint32_t mark=hle_scratch_mark(), data=hle_scratch(8);
            MEM32(data)=m.bpp;
            MEM32(data+4)=((uint32_t)m.height<<16)|m.width;
            uint32_t args[]={hle_resolve("S4x4.DisplayChangeCallback"),data};
            hle_call_guest(hle_resolve("EnumWindows"),2,args);
            hle_scratch_release(mark);
        }
        if (win32hle_trace) fprintf(stderr,"display mode %dx%dx%d flags=%u\n",m.width,m.height,m.bpp,flags);
    }
    RET(0,2);
}
const win32hle_shim s4x4_display_shims[]={
    {"S4x4.DisplayChangeCallback",notify_display_change},
    {"EnumDisplaySettingsA",enum_display},{"ChangeDisplaySettingsA",change_display},{NULL,NULL}
};
