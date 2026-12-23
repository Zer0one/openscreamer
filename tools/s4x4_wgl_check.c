/* Independent fixture using the game's PFD routine and the public guest ABI. */
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"

/* Read the procedure names discovered in the pinned PE; test their public
 * guest addresses against the extension set for this particular context. */
static int check_procedures(uint32_t proc, int compiled)
{
    const char *names=getenv("S4X4_EXTENSION_PROCEDURES");
    if (!names) {
        /* The fixture can also be invoked directly without the Python runner. */
        names="glLockArraysEXT glUnlockArraysEXT wglAllocateMemoryNV wglFreeMemoryNV "
              "glVertexArrayRangeNV glFlushVertexArrayRangeNV glGenFencesNV glDeleteFencesNV "
              "glSetFenceNV glTestFenceNV glFinishFenceNV glIsFenceNV glGetFenceivNV";
    }
    char *copy=strdup(names);
    if (!copy) return 0;
    unsigned count=0;
    int ok=1;
    char *state=NULL;
    for (char *name=strtok_r(copy," ",&state); name; name=strtok_r(NULL," ",&state)) {
        uint32_t guest_name=hle_guest_strdup(name);
        uint32_t address=hle_call_guest(proc,1,&guest_name);
        int expected=compiled && (!strcmp(name,"glLockArraysEXT") || !strcmp(name,"glUnlockArraysEXT"));
        if (!!address!=expected) ok=0;
        hle_heap_free(hle_ptr(guest_name));
        ++count;
    }
    free(copy);
    fprintf(stderr,"guest extension procedure lookups=%u %s\n",count,ok && count==13?"PASS":"FAIL");
    return ok && count==13;
}

/* Through the same 32-bit imports used by the game. Use a small drawable
 * region and read inside the triangle, away from rasterization edges. */
static int check_gl(void)
{
    uint32_t ext=GL_EXTENSIONS, query=hle_resolve("glGetString");
    uint32_t extensions=hle_call_guest(query,1,&ext);
    if (!extensions || hle_call_guest(query,1,&ext)!=extensions) return 0;
    for (uint32_t name=GL_VENDOR;name<=GL_VERSION;++name) {
        uint32_t value=hle_call_guest(query,1,&name);
        const char *native=(const char *)glGetString(name);
        if (!value || !native || strcmp(hle_ptr(value),native) || hle_call_guest(query,1,&name)!=value) return 0;
    }
    uint32_t proc=hle_resolve("wglGetProcAddress");
    uint32_t lock_name=hle_guest_strdup("glLockArraysEXT"), unlock_name=hle_guest_strdup("glUnlockArraysEXT");
    uint32_t lock=hle_call_guest(proc,1,&lock_name), unlock=hle_call_guest(proc,1,&unlock_name);
    int compiled=strstr(hle_ptr(extensions),"GL_EXT_compiled_vertex_array")!=NULL;
    if (!!lock!=compiled || !!unlock!=compiled || !check_procedures(proc,compiled)) return 0;
    uint32_t scratch=hle_va(hle_alloc(128));
    if (!scratch) return 0;
    uint32_t size_args[]={GL_MAX_TEXTURE_SIZE,scratch};
    GLint maximum=0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maximum);
    hle_call_guest(hle_resolve("glGetIntegerv"),2,size_args);
    if (maximum<=0 || MEM32(scratch)!=(uint32_t)maximum) return 0;
    uint32_t tex_args[]={1,scratch};
    hle_call_guest(hle_resolve("glGenTextures"),2,tex_args);
    uint32_t bind[]={GL_TEXTURE_2D,MEM32(scratch)};
    hle_call_guest(hle_resolve("glBindTexture"),2,bind);
    uint32_t mips[]={GL_TEXTURE_2D,GL_RGBA,2,2,GL_RGBA,GL_UNSIGNED_BYTE,scratch+8};
    if (hle_call_guest(hle_resolve("gluBuild2DMipmaps"),7,mips)) return 0;
    uint32_t level[]={GL_TEXTURE_2D,1,GL_TEXTURE_WIDTH,scratch+4};
    hle_call_guest(hle_resolve("glGetTexLevelParameteriv"),4,level);
    if (MEM32(scratch+4)!=1) return 0;
    hle_call_guest(hle_resolve("glDeleteTextures"),2,tex_args);

    uint32_t clear[]={0x3f800000,0,0x3f800000,0x3f800000}, mask=GL_COLOR_BUFFER_BIT;
    hle_call_guest(hle_resolve("glClearColor"),4,clear);
    hle_call_guest(hle_resolve("glClear"),1,&mask);
    uint32_t viewport[]={0,0,16,16};
    hle_call_guest(hle_resolve("glViewport"),4,viewport);
    const GLfloat verts[]={-1,-1,1,-1,-1,1};
    memcpy(hle_ptr(scratch+32),verts,sizeof verts);
    uint32_t vertices[]={2,GL_FLOAT,0,scratch+32}, array=GL_VERTEX_ARRAY;
    hle_call_guest(hle_resolve("glVertexPointer"),4,vertices);
    hle_call_guest(hle_resolve("glEnableClientState"),1,&array);
    uint32_t draw[]={GL_TRIANGLES,0,3};
    if (lock) hle_call_guest(lock,2,draw+1);
    hle_call_guest(hle_resolve("glDrawArrays"),3,draw);
    if (unlock) hle_call_guest(unlock,0,NULL);
    hle_call_guest(hle_resolve("glDisableClientState"),1,&array);
    uint32_t pixel[]={2,2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,scratch+64};
    hle_call_guest(hle_resolve("glReadPixels"),7,pixel);
    if (MEM32(scratch+64)!=0xffffffff) return 0;
    pixel[0]=pixel[1]=14;
    hle_call_guest(hle_resolve("glReadPixels"),7,pixel);
    if (MEM32(scratch+64)!=0xffff00ff) return 0;
    uint32_t fog[]={GL_FOG_DENSITY,0x3f000000}, fog_color[]={GL_FOG_COLOR,scratch+80};
    MEM32(scratch+80)=0x3f000000;
    hle_call_guest(hle_resolve("glFogf"),2,fog);
    hle_call_guest(hle_resolve("glFogfv"),2,fog_color);
    GLfloat density=0,color[4]={0};
    glGetFloatv(GL_FOG_DENSITY,&density);
    glGetFloatv(GL_FOG_COLOR,color);
    if (density!=0.5f || color[0]!=0.5f || color[1]!=0.0f) return 0;
    uint32_t width=0x3f800000, blend[]={GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA};
    hle_call_guest(hle_resolve("glLineWidth"),1,&width);
    hle_call_guest(hle_resolve("glBlendFunc"),2,blend);
    glRasterPos2f(0,0);
    MEM32(scratch+64)=0xffffff00;
    uint32_t pixels[]={1,1,GL_RGBA,GL_UNSIGNED_BYTE,scratch+64};
    hle_call_guest(hle_resolve("glDrawPixels"),5,pixels);
    hle_call_guest(hle_resolve("glFlush"),0,NULL);
    hle_call_guest(hle_resolve("glFinish"),0,NULL);
    MEM32(scratch+64)=0;
    pixel[0]=pixel[1]=8;
    hle_call_guest(hle_resolve("glReadPixels"),7,pixel);
    int ok=MEM32(scratch+64)==0xffffff00 && hle_call_guest(hle_resolve("glGetError"),0,NULL)==GL_NO_ERROR;
    fprintf(stderr,"guest GL max_texture=%d extensions='%s' mip_width=1 triangle/clear pixels %s\n",
            maximum,(char *)hle_ptr(extensions),ok?"PASS":"FAIL");
    hle_heap_free(hle_ptr(scratch));
    hle_heap_free(hle_ptr(lock_name));
    hle_heap_free(hle_ptr(unlock_name));
    return ok;
}

int s4x4_check_wgl(void)
{
    mach_enter();
    uint32_t creation[12]={0,hle_guest_strdup("STATIC"),0,0,0,0,640,480};
    uint32_t hwnd=hle_call_guest(hle_resolve("CreateWindowExA"),12,creation);
    uint32_t dc=hle_call_guest(hle_resolve("GetDC"),1,&hwnd);
    uint32_t rc_create=hle_resolve("wglCreateContext"), rc_delete=hle_resolve("wglDeleteContext");
    uint32_t bind=hle_resolve("wglMakeCurrent"), get_dc=hle_resolve("wglGetCurrentDC");
    uint32_t get_rc=hle_resolve("wglGetCurrentContext"), format[]={dc,16};
    int ok=hwnd && dc && !hle_call_guest(rc_create,1,&dc) && hle_call_guest(S4X4_PIXEL_FORMAT,2,format)==1;
    uint32_t rc=hle_call_guest(rc_create,1,&dc);
    uint32_t pair[]={dc,rc}, none[]={0,0};
    ok=ok && rc && !hle_call_guest(get_rc,0,NULL) && hle_call_guest(bind,2,pair) &&
       hle_call_guest(get_dc,0,NULL)==dc && hle_call_guest(get_rc,0,NULL)==rc;
    if (ok) ok=check_gl() && hle_call_guest(hle_resolve("SwapBuffers"),1,&dc);
    /* SDL context creation binds implicitly. WGL creation must preserve rc. */
    uint32_t second=hle_call_guest(rc_create,1,&dc);
    ok=ok && second && second!=rc && hle_call_guest(get_rc,0,NULL)==rc &&
       glGetString(GL_RENDERER)!=NULL && hle_call_guest(bind,2,none) &&
       !hle_call_guest(get_rc,0,NULL) && !hle_call_guest(get_dc,0,NULL);
    pair[1]=second;
    ok=ok && hle_call_guest(bind,2,pair) && hle_call_guest(rc_delete,1,&second) &&
       !hle_call_guest(get_rc,0,NULL) && !hle_call_guest(bind,2,pair) &&
       hle_call_guest(rc_delete,1,&rc) && !hle_call_guest(rc_delete,1,&rc);
    uint32_t release[]={hwnd,dc};
    ok=ok && hle_call_guest(hle_resolve("ReleaseDC"),2,release) && !hle_call_guest(rc_create,1,&dc);
    uint32_t destroy=hle_resolve("DestroyWindow");
    ok=ok && hle_call_guest(destroy,1,&hwnd);
    /* The original Drive transition destroys its menu HWND and creates a
     * fresh one. POD can reuse the numeric handle immediately. */
    hwnd=hle_call_guest(hle_resolve("CreateWindowExA"),12,creation);
    dc=hle_call_guest(hle_resolve("GetDC"),1,&hwnd);
    format[0]=dc;
    ok=ok && hwnd && dc && hle_call_guest(S4X4_PIXEL_FORMAT,2,format)==1;
    pair[0]=dc; pair[1]=hle_call_guest(rc_create,1,&dc);
    ok=ok && pair[1] && hle_call_guest(bind,2,pair) && check_gl() &&
       hle_call_guest(bind,2,none) && hle_call_guest(rc_delete,1,&pair[1]) &&
       hle_call_guest(destroy,1,&hwnd);
    mach_leave();
    fprintf(stderr,"original PFD, native readback and WGL lifetime %s\n",ok?"PASS":"FAIL");
    return ok?0:1;
}
