/* Adapted from POD native port, MIT; see third_party/pod_glide/LICENSE. */
#ifndef OS_GLIDE_STATE_LAYOUT_H
#define OS_GLIDE_STATE_LAYOUT_H
/* Shared C/Metal state indices. Keep this header independent of host APIs. */
enum {
    GS_WIDTH,GS_HEIGHT,GS_DEPTH_MODE,GS_DEPTH_CMP,
    GS_COLOR_FUNC,GS_COLOR_FACTOR,GS_COLOR_LOCAL,GS_COLOR_OTHER,
    GS_COLOR_INVERT,GS_ALPHA_SOURCE,GS_KEY_MODE,GS_KEY_COLOR,
    GS_FOG_COLOR,GS_FOG_MODE,GS_DEPTH_WRITE,GS_TEXTURE,
    GS_SRC_RGB,GS_DST_RGB,GS_SRC_ALPHA,GS_DST_ALPHA,
    GS_LEFT,GS_TOP,GS_RIGHT,GS_BOTTOM,
    GS_MIN_FILTER,GS_MAG_FILTER,GS_CLAMP_S,GS_CLAMP_T,GS_MIPMAP,
    GS_TEX_FUNC,GS_TEX_INVERT,GS_TEX_ALPHA_INVERT,GS_PARAMETER_COUNT
};
enum { GS_FLOAT_COUNT=80 };
/* The preceding 64 floats (8..71) hold the Voodoo fog table. */
#define GS_SST1_WRITE 72
/* Native same-object painter layers; 0 is ordinary scene depth, 1..255 owners. */
#define GS_SURFACE_OWNER 73
#define GS_RASTER_X 74
#define GS_RASTER_Y 75
#endif
