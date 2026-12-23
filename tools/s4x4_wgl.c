/* WGL for the standalone diagnostic's single game window and render thread.
 * Guest handles are integers. SDL owns the private Cocoa drawable and GL contexts. */
#define GL_SILENCE_DEPRECATION
#include <SDL2/SDL.h>
#include <OpenGL/gl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"
#include "s4x4_frontend.h"

enum { PFD_SIZE=40, PFD_FLAGS=0x25, FORMAT=1 };
typedef struct DC { uint32_t hdc, hwnd; struct DC *next; } DC;
typedef struct RC { uint32_t handle; SDL_GLContext gl; uint32_t strings[4]; struct RC *next; } RC;
static DC *dcs;
static RC *contexts;
static SDL_Window *drawable;
static uint32_t window_owner,current_dc,current_rc,next_rc=0x57470000;
static int installed,video_initialized;
static uint8_t descriptor[PFD_SIZE];

static DC *find_dc(uint32_t hdc)
{
    for (DC *d=dcs;d;d=d->next) if (d->hdc==hdc) return d;
    return NULL;
}
static RC *find_rc(uint32_t handle)
{
    for (RC *r=contexts;r;r=r->next) if (r->handle==handle) return r;
    return NULL;
}
static void get_dc(void)
{
    uint32_t hwnd=A32(0);
    if (hwnd && !hle_is_window(hwnd)) RET(0,1);
    DC *d=malloc(sizeof *d);
    if (!d) RET(0,1);
    uint32_t hdc=hle_gdi_window_dc();
    if (!hdc) {free(d); RET(0,1);}
    *d=(DC){hdc,hwnd,dcs};
    dcs=d;
    RET(hdc,1);
}
static void release_dc(void)
{
    DC **link=&dcs;
    while (*link && (*link)->hdc!=A32(1)) link=&(*link)->next;
    DC *d=*link;
    if (!d || d->hwnd!=A32(0) || d->hdc==current_dc) RET(0,2);
    *link=d->next;
    hle_gdi_release_dc(d->hdc);
    free(d);
    RET(1,2);
}
static int attribute(SDL_GLattr attr)
{
    int n=0;
    return SDL_GL_GetAttribute(attr,&n)==0 ? n : -1;
}
/* Only advertise capabilities that the guest ABI can actually use. Both CVA
 * entry points must exist on the current driver. The original renderer has
 * an ordinary client-array path for drivers without compiled vertex arrays. */
static int compiled_arrays(void)
{
    return current_rc && SDL_GL_ExtensionSupported("GL_EXT_compiled_vertex_array") &&
           SDL_GL_GetProcAddress("glLockArraysEXT") && SDL_GL_GetProcAddress("glUnlockArraysEXT");
}
static void get_string(void)
{
    RC *r=find_rc(current_rc);
    GLenum name=A32(0);
    if (!r) RET(0,1);
    const char *s=(const char *)glGetString(name);
    if (!s || name<GL_VENDOR || name>GL_EXTENSIONS) RET(0,1);
    uint32_t *slot=&r->strings[name-GL_VENDOR];
    if (!*slot) {
        char extensions[96]="";
        if (name==GL_EXTENSIONS) {
            if (SDL_GL_ExtensionSupported("GL_EXT_texture_filter_anisotropic"))
                strcpy(extensions,"GL_EXT_texture_filter_anisotropic");
            if (compiled_arrays()) {
                if (*extensions) strcat(extensions," ");
                strcat(extensions,"GL_EXT_compiled_vertex_array");
            }
            s=extensions;
        }
        *slot=hle_guest_strdup(s);
        if (win32hle_trace) fprintf(stderr,"GL string %04x = %s\n",name,s);
    }
    RET(*slot,1);
}
static void lock_arrays(void)
{
    typedef void (*Lock)(GLint,GLsizei);
    Lock lock=(Lock)SDL_GL_GetProcAddress("glLockArraysEXT");
    if (compiled_arrays()) lock(A32(0),A32(1));
    RETV(2);
}
static void unlock_arrays(void)
{
    typedef void (*Unlock)(void);
    Unlock unlock=(Unlock)SDL_GL_GetProcAddress("glUnlockArraysEXT");
    if (compiled_arrays()) unlock();
    RETV(0);
}
static void get_proc(void)
{
    const char *name=ASTR(0);
    if (name && compiled_arrays() && (!strcmp(name,"glLockArraysEXT") || !strcmp(name,"glUnlockArraysEXT")))
        RET(hle_resolve(name),1);
    RET(0,1);
}
static void free_strings(RC *r)
{
    for (unsigned i=0;i<4;i++)
        if (r->strings[i]) hle_heap_free(hle_ptr(r->strings[i]));
}
static void close_backend(void)
{
    if (current_rc) SDL_GL_MakeCurrent(NULL,NULL);
    while (contexts) {
        RC *r=contexts;
        contexts=r->next;
        SDL_GL_DeleteContext(r->gl);
        free(r);
    }
    if (drawable) {
        s4x4_attach_window(NULL,0);
        SDL_DestroyWindow(drawable);
        drawable=NULL;
    }
    while (dcs) {
        DC *d=dcs;
        dcs=d->next;
        hle_gdi_release_dc(d->hdc);
        free(d);
    }
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}
static int prepare(DC *dc,int requested_depth)
{
    if (!dc || !dc->hwnd || !hle_is_window(dc->hwnd)) return 0;
    int x,y,r,b;
    if (!hle_window_screen_rect(dc->hwnd,&x,&y,&r,&b) || r<=x || b<=y) return 0;
    if (drawable) {
        if (dc->hwnd!=window_owner) return 0;
        int width,height;
        SDL_GetWindowSize(drawable,&width,&height);
        if (width!=r-x || height!=b-y) SDL_SetWindowSize(drawable,r-x,b-y);
        return 1;
    }
    if (!video_initialized) {
        if (SDL_InitSubSystem(SDL_INIT_VIDEO)<0) goto failed;
        atexit(close_backend);
        video_initialized=1;
    }
    SDL_GLContext old=SDL_GL_GetCurrentContext();
    SDL_Window *old_window=SDL_GL_GetCurrentWindow();
    int depths[]={requested_depth,24,16};
    for (size_t i=0;i<sizeof depths/sizeof depths[0];i++) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,0);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,2);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,1);
        SDL_GL_SetAttribute(SDL_GL_ACCELERATED_VISUAL,1);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);
        SDL_GL_SetAttribute(SDL_GL_RED_SIZE,5);
        SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE,6);
        SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE,5);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,depths[i]);
        SDL_Window *w=SDL_CreateWindow("Screamer 4x4 GL probe",SDL_WINDOWPOS_UNDEFINED,
            SDL_WINDOWPOS_UNDEFINED,r-x,b-y,SDL_WINDOW_HIDDEN|SDL_WINDOW_OPENGL);
        if (!w) continue;
        SDL_GLContext probe=SDL_GL_CreateContext(w);
        if (!probe) {SDL_DestroyWindow(w);continue;}
        int red=attribute(SDL_GL_RED_SIZE),green=attribute(SDL_GL_GREEN_SIZE);
        int blue=attribute(SDL_GL_BLUE_SIZE),alpha=attribute(SDL_GL_ALPHA_SIZE);
        int depth=attribute(SDL_GL_DEPTH_SIZE),stencil=attribute(SDL_GL_STENCIL_SIZE);
        int ok=red>=5 && green>=5 && blue>=5 && alpha>=0 && depth>=16 && stencil>=0 &&
               attribute(SDL_GL_DOUBLEBUFFER)==1 && attribute(SDL_GL_ACCELERATED_VISUAL)==1;
        if (ok) {
            descriptor[0]=PFD_SIZE; descriptor[2]=1; descriptor[4]=PFD_FLAGS;
            descriptor[9]=red+green+blue; descriptor[10]=red; descriptor[11]=green+blue;
            descriptor[12]=green; descriptor[13]=blue; descriptor[14]=blue;
            descriptor[16]=alpha; descriptor[17]=alpha ? red+green+blue : 0;
            descriptor[23]=depth; descriptor[24]=stencil;
        }
        if (SDL_GL_MakeCurrent(old_window,old)<0) ok=0;
        SDL_GL_DeleteContext(probe);
        if (ok) {
            drawable=w;
            window_owner=dc->hwnd;
            if (s4x4_playing) {
                SDL_SetWindowTitle(w,"Screamer 4x4");
                SDL_SetWindowPosition(w,SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED);
                SDL_ShowWindow(w);
                SDL_RaiseWindow(w);
                if (getenv("S4X4_FULLSCREEN") && atoi(getenv("S4X4_FULLSCREEN")))
                    SDL_SetWindowFullscreen(w,SDL_WINDOW_FULLSCREEN_DESKTOP);
            }
            s4x4_attach_window(w,dc->hwnd);
            return 1;
        }
        SDL_DestroyWindow(w);
    }
failed:
    fprintf(stderr,"WGL drawable unavailable: %s\n",SDL_GetError());
    return 0;
}
/* USER32 may reuse the same integer HWND immediately after the frontend
 * destroys it. A new window still needs its own pixel-format installation. */
static void destroy_window(void)
{
    uint32_t hwnd=A32(0);
    for (const win32hle_shim *s=win32hle_user32;s->name;s++) {
        if (strcmp(s->name,"DestroyWindow")) continue;
        s->fn();
        if (g_eax && drawable && hwnd==window_owner) {
            s4x4_attach_window(NULL,0);
            if (current_rc) SDL_GL_MakeCurrent(NULL,NULL);
            current_dc=current_rc=window_owner=0;
            SDL_DestroyWindow(drawable);
            drawable=NULL;
            installed=0;
            memset(descriptor,0,sizeof descriptor);
            DC **link=&dcs;
            while (*link) {
                DC *d=*link;
                if (d->hwnd!=hwnd) { link=&d->next; continue; }
                *link=d->next;
                hle_gdi_release_dc(d->hdc);
                free(d);
            }
        }
        return;
    }
    RET(0,1);
}
static void choose(void)
{
    uint32_t p=A32(1);
    if (!p || MEM16(p)!=PFD_SIZE || MEM16(p+2)!=1 || MEM8(p+8)!=0 ||
        MEM8(p+26)!=0 || (MEM32(p+4)&PFD_FLAGS)!=PFD_FLAGS) RET(0,2);
    if (!prepare(find_dc(A32(0)),MEM8(p+23))) RET(0,2);
    if (win32hle_trace) fprintf(stderr,"WGL PFD requested %u/%u selected %u/%u double-buffered\n",
        MEM8(p+9),MEM8(p+23),descriptor[9],descriptor[23]);
    RET(FORMAT,2);
}
static int owner_dc(uint32_t hdc)
{
    DC *d=find_dc(hdc);
    return drawable && d && d->hwnd==window_owner && hle_is_window(d->hwnd);
}
static void describe(void)
{
    if (!owner_dc(A32(0)) || A32(1)!=FORMAT) RET(0,4);
    if (A32(3)) memcpy(APTR(3),descriptor,A32(2)<PFD_SIZE ? A32(2) : PFD_SIZE);
    RET(1,4);
}
static void set_format(void)
{
    if (!owner_dc(A32(0)) || installed || A32(1)!=FORMAT) RET(0,3);
    installed=1;
    RET(1,3);
}
static void create_rc(void)
{
    if (!installed || !owner_dc(A32(0))) RET(0,1);
    RC *r=calloc(1,sizeof *r);
    if (!r) RET(0,1);
    SDL_GLContext old=SDL_GL_GetCurrentContext();
    SDL_Window *old_window=SDL_GL_GetCurrentWindow();
    r->gl=SDL_GL_CreateContext(drawable);
    if (!r->gl || SDL_GL_MakeCurrent(old_window,old)<0) {
        if (r->gl) SDL_GL_DeleteContext(r->gl);
        free(r); RET(0,1);
    }
    r->handle=++next_rc; r->next=contexts; contexts=r;
    RET(r->handle,1);
}
static void make_current(void)
{
    uint32_t dc=A32(0), handle=A32(1);
    RC *r=find_rc(handle);
    if (handle && (!r || !owner_dc(dc))) RET(0,2);
    if (SDL_GL_MakeCurrent(handle ? drawable : NULL,r ? r->gl : NULL)<0) RET(0,2);
    current_dc=handle ? dc : 0; current_rc=handle;
    if (win32hle_trace && handle)
        fprintf(stderr,"WGL current dc=%08x rc=%08x renderer=%s version=%s\n",
                dc,handle,glGetString(GL_RENDERER),glGetString(GL_VERSION));
    RET(1,2);
}
static void get_current_dc(void) { RET(current_dc,0); }
static void get_current_rc(void) { RET(current_rc,0); }
static void delete_rc(void)
{
    RC **link=&contexts;
    while (*link && (*link)->handle!=A32(0)) link=&(*link)->next;
    RC *r=*link;
    if (!r) RET(0,1);
    if (current_rc==r->handle) {
        if (SDL_GL_MakeCurrent(NULL,NULL)<0) RET(0,1);
        current_dc=current_rc=0;
    }
    *link=r->next; free_strings(r); SDL_GL_DeleteContext(r->gl); free(r);
    RET(1,1);
}
/* Only the diagnostic capture mode reads back the back buffer. Keep the
 * latest complete swap so a menu under continuous animation can be captured
 * at the checkpoint after the initial sample limit. */
static uint8_t *last_pixels;
static int last_width,last_height;
static void save_pixels(const char *filename)
{
    const char *dir=getenv("S4X4_CAPTURE_DIR");
    if (!dir || !last_pixels) return;
    char path[4096];
    int n=snprintf(path,sizeof path,"%s/%s",dir,filename);
    if (n<0 || (size_t)n>=sizeof path) return;
    FILE *f=fopen(path,"wb");
    if (!f) return;
    fprintf(f,"P6\n%d %d\n255\n",last_width,last_height);
    size_t stride=(size_t)last_width*3;
    for (int y=last_height;y-- >0;) fwrite(last_pixels+(size_t)y*stride,1,stride,f);
    fclose(f);
}
void s4x4_capture_checkpoint(void)
{
    save_pixels("checkpoint.ppm");
    free(last_pixels);
    last_pixels=NULL;
}
static void capture_swap(void)
{
    static unsigned count;
    if (!getenv("S4X4_CAPTURE_DIR")) return;
    int width,height;
    SDL_GL_GetDrawableSize(drawable,&width,&height);
    if (width<=0 || height<=0 || width>8192 || height>8192) return;
    if (!last_pixels || width!=last_width || height!=last_height) {
        uint8_t *pixels=realloc(last_pixels,(size_t)width*height*3);
        if (!pixels) return;
        last_pixels=pixels; last_width=width; last_height=height;
    }
    GLint read,alignment;
    glGetIntegerv(GL_READ_BUFFER,&read);
    glGetIntegerv(GL_PACK_ALIGNMENT,&alignment);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT,1);
    glReadPixels(0,0,width,height,GL_RGB,GL_UNSIGNED_BYTE,last_pixels);
    glPixelStorei(GL_PACK_ALIGNMENT,alignment);
    glReadBuffer(read);
    const char *setting=getenv("S4X4_CAPTURE_LIMIT");
    unsigned limit=setting ? (unsigned)strtoul(setting,NULL,10) : 8;
    if (++count<=limit && count<=256) {
        char filename[32];
        snprintf(filename,sizeof filename,"swap-%02u.ppm",count);
        save_pixels(filename);
    }
}
void s4x4_probe_swap(void);
static void swap_buffers(void)
{
    if (!current_rc || !owner_dc(A32(0))) RET(0,1);
    capture_swap();
    SDL_GL_SwapWindow(drawable);
    if (s4x4_playing) s4x4_pump_input();
    s4x4_probe_swap();
    RET(1,1);
}
const win32hle_shim s4x4_wgl_shims[]={
    {"DestroyWindow",destroy_window},{"GetDC",get_dc},{"ReleaseDC",release_dc},{"ChoosePixelFormat",choose},
    {"DescribePixelFormat",describe},{"SetPixelFormat",set_format},
    {"wglCreateContext",create_rc},{"wglMakeCurrent",make_current},
    {"wglGetCurrentDC",get_current_dc},{"wglGetCurrentContext",get_current_rc},
    {"SwapBuffers",swap_buffers},{"wglGetProcAddress",get_proc},{"glGetString",get_string},
    {"glLockArraysEXT",lock_arrays},{"glUnlockArraysEXT",unlock_arrays},{"wglDeleteContext",delete_rc},{NULL,NULL}
};
