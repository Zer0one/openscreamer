/* Diagnostics for the hash-pinned 4x4 GL executable. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"

/* Called at entry to the original selector, after the real list was built. */
void s4x4_check_mode_list(void)
{
    uint32_t node=MEM32(S4X4_DISPLAY_HEAD), total=MEM32(S4X4_DISPLAY_COUNT);
    if (!node && !total) return; /* isolated mode-switch fixture */
    int dims[HLE_DD_MAX_MODES][2], w=0,h=0;
    hle_screen_desktop(&w,&h);
    int n=hle_dd_modes(w,h,dims);
    int seen[2][HLE_DD_MAX_MODES]={{0}};
    int valid=total==(uint32_t)(2*n);
    /* 0x4032f0 retains existing entries and appends newly discovered modes.
     * Once Cocoa is up, its desktop mode may be appended after both depths. */
    for (unsigned j=0;j<total && valid;j++) {
        if (!node) { valid=0; break; }
        uint32_t depth=MEM32(node+8);
        int i=0;
        while (i<n && (MEM32(node)!=(uint32_t)dims[i][0] ||
                       MEM32(node+4)!=(uint32_t)dims[i][1])) ++i;
        if (i==n || (depth!=16 && depth!=32) || seen[depth==32][i]++) {
            valid=0; break;
        }
        node=MEM32(node+12);
    }
    if (!valid || node) {
        fprintf(stderr,"invalid guest modes=%u expected=%u desktop=%dx%d next=%08x\n",total,2*n,w,h,node);
        exit(72);
    }
    fprintf(stderr,"verified guest modes=%u resolutions=%d depths=16,32\n",total,n);
}

static uint32_t test_window, notifications;
static void observe_message(uint32_t hwnd,uint32_t msg,uint32_t wp,uint32_t lp)
{
    if (hwnd==test_window && msg==0x7e && wp==32 && lp==((600u<<16)|800)) ++notifications;
}
int s4x4_check_display(void)
{
    mach_enter();
    uint32_t get=hle_resolve("EnumDisplaySettingsA"), set=hle_resolve("ChangeDisplaySettingsA");
    uint32_t p=hle_scratch(152);
    memset(hle_ptr(p),0xa5,152);
    MEM16(p+36)=148;
    uint32_t query[]={0,UINT32_MAX,p};
    int ok=hle_call_guest(get,3,query)==1;
    uint32_t width=MEM32(p+108), height=MEM32(p+112), bpp=MEM32(p+104);
    uint32_t create[]={0,hle_guest_strdup("STATIC"),0,0,0,0,width,height,0,0,0,0};
    test_window=hle_call_guest(hle_resolve("CreateWindowExA"),12,create);
    ok=ok && test_window;
    hle_proc_hook=observe_message;
    uint32_t request[]={800,600,32};
    /* Run the game's real indexed search and CDS_FULLSCREEN call. */
    ok=ok && hle_call_guest(S4X4_DISPLAY_SELECT,3,request)==1 && hle_call_guest(get,3,query)==1 &&
       MEM32(p+108)==800 && MEM32(p+112)==600 && MEM32(p+104)==32 && MEM32(p+120)==60;
    int left,top,right,bottom;
    ok=ok && notifications==1 && hle_window_screen_rect(test_window,&left,&top,&right,&bottom) &&
       right-left==800 && bottom-top==600;
    uint32_t metric=hle_resolve("GetSystemMetrics"), mx=0,my=1;
    ok=ok && hle_call_guest(metric,1,&mx)==800 && hle_call_guest(metric,1,&my)==600;
    uint32_t apply[]={p,2}; /* test another supported mode and a bad one */
    MEM32(p+108)=640; MEM32(p+112)=480;
    ok=ok && hle_call_guest(set,2,apply)==0;
    MEM32(p+108)=333;
    ok=ok && (int32_t)hle_call_guest(set,2,apply)==-2;
    ok=ok && hle_call_guest(get,3,query)==1 && MEM32(p+108)==800;
    uint32_t reset[]={0,0};
    ok=ok && hle_call_guest(set,2,reset)==0 && hle_call_guest(get,3,query)==1 &&
        MEM32(p+108)==width && MEM32(p+112)==height && MEM32(p+104)==bpp;
    query[1]=0x7fffffff;
    ok=ok && hle_call_guest(get,3,query)==0 && MEM32(p+148)==0xa5a5a5a5;
    hle_proc_hook=NULL;
    mach_leave();
    fprintf(stderr,"original mode selection, metrics, test, rejection and restore %s\n",ok?"PASS":"FAIL");
    return ok?0:1;
}
