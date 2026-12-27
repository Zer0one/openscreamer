#include "common/glide/glide_gl_host.h"
int os_gl_load(os_gl *to, os_gl_function (*find)(const char *name), const char **missing)
{
#define X(name) if (!(to->name = (__typeof__(to->name))find("gl" #name))) { *missing = "gl" #name; return 0; }
    OS_GL_FUNCTIONS(X)
#undef X
    to->TextureBarrierNV = (__typeof__(to->TextureBarrierNV))find("glTextureBarrierNV");
    return 1;
}
