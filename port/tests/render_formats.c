#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "engine/render_format.h"
#include "common/series/shadow.h"
int main(void)
{
    /* Visible car/shadow pairs in an original S2 3Dfx DOSBox-X race snapshot. */
    const int pair[][4] = {
        {-143348,2983,-143366,2959}, {-142009,4599,-142027,4575},
        {-141740,152,-141755,126}, {-139255,9347,-139274,9324}
    };
    int anchor[2];
    for (size_t i=0; i<sizeof pair/sizeof pair[0]; ++i) {
        assert(series_shadow_anchor(anchor,pair[i][0],pair[i][1],-127796,22744));
        assert(anchor[0]==pair[i][2] && anchor[1]==pair[i][3]);
    }
    assert(!series_shadow_anchor(anchor,0,0,0,0));
    assert(!series_shadow_anchor(anchor,46341,0,0,0));
    /* Every RGB565 colour survives host presentation conversion exactly. */
    for (unsigned i = 0; i <= 65535; ++i) assert(os_pack565(os_rgb565((uint16_t)i)) == i);
    uint32_t pal[256] = {0}; pal[23] = 0xff987654;
    assert(os_pixel_rgb(23, pal) == pal[23]);
    assert(os_pixel_rgb(os_pixel565(0xf800), pal) == 0xffff0000);
    assert(os_pixel_rgb(os_pixel565(0x07e0), pal) == 0xff00ff00);
    assert(os_pixel_rgb(os_pixel565(0x001f), pal) == 0xff0000ff);
    uint8_t hic[1032] = {0}; uint16_t out[256];
    hic[520] = 0xe0; hic[521] = 7;
    assert(os_hic_palette(hic, sizeof hic, 512, out) && out[0] == 0x07e0);
    assert(!os_hic_palette(hic, sizeof hic - 1, 512, out));
    assert(!os_hic_palette(hic, sizeof hic, UINT32_MAX, out));
    assert(!os_hic_palette(NULL, sizeof hic, 0, out));
    uint8_t dark[256] = {0}; dark[23] = 4;
    assert(os_pixel_darken(23, 0.5f, dark) == 4);
    assert((os_pixel_darken(os_pixel565(0xffff), 0.5f, dark) & 65535) == 0x7bef);
    assert(os_half565(0xf800, 0x001f) == 0x780f);
    /* The x87 smoke table gives 13, 14 for these first two blend levels. */
    assert(os_mix565(13u << 11, 28u << 11, 1) == 13u << 11);
    assert(os_mix565(13u << 11, 28u << 11, 2) == 14u << 11);
    for (unsigned c = 0; c <= 65535; ++c) {
        assert(os_mix565((uint16_t)c, 0, 0) == c);
        assert(os_mix565((uint16_t)c, 0, 15) == 0);
        assert(os_mix565((uint16_t)c, 0xffff, 15) == 0xffff);
        assert(os_brighten565((uint16_t)c, 0) == c);
    }
    puts("PASS indexed/RGB565 frame formats, all 65536 colours, HIC bounds, independent darkening");
    return 0;
}
