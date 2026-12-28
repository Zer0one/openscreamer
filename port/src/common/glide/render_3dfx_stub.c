#include "common/glide/render_3dfx.h"
#include "common/glide/logo.h"
#include <stdio.h>
int os_3dfx_available(void) { return 0; }
int logo_part(void) { return 0; }
void logo_card_close(void) {}
void logo_state_list(struct os_state *io) { (void)io; }
os_3dfx *os_3dfx_open(unsigned w, unsigned h, char *e, size_t n)
{ (void)w; (void)h; if (e && n) snprintf(e, n, "3DFX backend not built"); return NULL; }
void os_3dfx_close(os_3dfx *r) { (void)r; }
void os_3dfx_rally_fog_target(os_3dfx *r,uint32_t colour){(void)r;(void)colour;}
void os_3dfx_fog_get(const os_3dfx *r,os_3dfx_fog *fog){(void)r;*fog=(os_3dfx_fog){0};}
int os_3dfx_fog_set(os_3dfx *r,const os_3dfx_fog *fog){(void)r;(void)fog;return -1;}
int os_3dfx_scene_depth(os_3dfx *r,int enabled){(void)r;(void)enabled;return -1;}
int os_3dfx_profile(os_3dfx *r,int profile){(void)r;(void)profile;return -1;}
int os_3dfx_begin(os_3dfx *r, const uint32_t *b, size_t n) { (void)r; (void)b; (void)n; return -1; }
int os_3dfx_rally_backdrop(os_3dfx *r,const os_3dfx_backdrop *v,const uint8_t *bck,uint16_t ground)
{ (void)r; (void)v; (void)bck; (void)ground; return -1; }
int os_3dfx_draw(os_3dfx *r, const os_3dfx_material *m, const os_3dfx_vertex v[3], float a, float b, uint32_t c)
{ (void)r; (void)m; (void)v; (void)a; (void)b; (void)c; return -1; }
int os_3dfx_rally_needle(os_3dfx *r,const int p[4][2],uint32_t *out,size_t bytes)
{ (void)r; (void)p; (void)out; (void)bytes; return -1; }
int os_3dfx_rally_menu_shade(os_3dfx *r) { (void)r; return -1; }
int os_3dfx_rally_menu_clear_white(os_3dfx *r) { (void)r;return -1; }
int os_3dfx_rally_menu_fade(os_3dfx *r,int white,unsigned level) { (void)r;(void)white;(void)level;return -1; }
int os_3dfx_end(os_3dfx *r, uint32_t *b, size_t n) { (void)r; (void)b; (void)n; return -1; }

int os_gpu_backend_available(int backend) { (void)backend; return 0; }
const char *os_gpu_backend_name(int backend) { (void)backend; return "SDL"; }
os_3dfx *os_3dfx_open_backend(int backend,unsigned w,unsigned h,char *e,size_t n)
{ (void)backend; return os_3dfx_open(w,h,e,n); }
