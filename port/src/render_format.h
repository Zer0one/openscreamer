#ifndef OS_RENDER_FORMAT_H
#define OS_RENDER_FORMAT_H
#include <stddef.h>
#include <stdint.h>

/* A framebuffer value is either a palette index or a tagged RGB565 colour.
 * Presentation resolves indices late, preserving the original palette fades.
 * No frontend, window, clock or graphics API belongs in this interface. */
#ifdef MISTER_HYBRID
typedef uint8_t os_pixel;
#else
typedef uint32_t os_pixel;
#endif
enum { OS_RGB565 = 0x10000u };
static inline uint16_t os_read16(const uint8_t *p) { return (uint16_t)(p[0] | (uint16_t)p[1] << 8); }
static inline os_pixel os_pixel565(uint16_t c) { return (os_pixel)(OS_RGB565 | c); }
static inline uint32_t os_rgb565(uint16_t c)
{
    unsigned r = c >> 11, g = c >> 5 & 63, b = c & 31;
    return 0xff000000u | (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}
static inline uint16_t os_pack565(uint32_t c)
{ return (uint16_t)((c >> 8 & 0xf800) | (c >> 5 & 0x7e0) | (c >> 3 & 31)); }
/* START65's 16-level channel tables interpolate in the native 5/6/5 domain.
 * In particular the shadow is not an opaque texel from its HIC palette. */
static inline unsigned os_mix565_channel(int from, int to, double keep)
{
    return (unsigned)(to + (from - to) * keep);
}
static inline uint16_t os_mix565(uint16_t from, uint16_t to, unsigned amount)
{
    if (amount > 15) amount = 15;
    /* START65H 442de..44328 stores the remaining fraction as float, then
     * interpolates towards the destination channel with x87 precision. */
    float keep = (float)(15 - amount) * (1.0f / 15.0f);
    return (uint16_t)(os_mix565_channel(from >> 11, to >> 11, keep) << 11 |
        os_mix565_channel(from >> 5 & 63, to >> 5 & 63, keep) << 5 |
        os_mix565_channel(from & 31, to & 31, keep));
}
static inline uint16_t os_brighten565(uint16_t from, unsigned amount)
{
    if (amount > 15) amount = 15;
    unsigned r = (from >> 11) * (15 + amount) / 15;
    unsigned g = (from >> 5 & 63) * (15 + amount) / 15;
    unsigned b = (from & 31) * (15 + amount) / 15;
    return (uint16_t)((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (b > 31 ? 31 : b));
}
static inline uint16_t os_half565(uint16_t a, uint16_t b)
{
    return (uint16_t)((((a >> 11) + (b >> 11)) / 2) << 11 |
        (((a >> 5 & 63) + (b >> 5 & 63)) / 2) << 5 | (((a & 31) + (b & 31)) / 2));
}
static inline uint32_t os_pixel_rgb(os_pixel p, const uint32_t palette[256])
{ return p & OS_RGB565 ? os_rgb565((uint16_t)p) : palette[p & 255]; }
static inline void os_pixels_fill(os_pixel *p, os_pixel c, size_t count)
{ for (size_t i = 0; i < count; ++i) p[i] = c; }
static inline os_pixel os_pixel_darken(os_pixel p, float k, const uint8_t indexed[256])
{
    if (!(p & OS_RGB565)) return indexed[p];
    unsigned c = p & 65535;
    return os_pixel565((uint16_t)((unsigned)((c >> 11) * k) << 11 |
        (unsigned)((c >> 5 & 63) * k) << 5 | (unsigned)((c & 31) * k)));
}
/* The high-colour MLB keeps 32-byte records; the second half points at a
 * 512-byte palette in HIC's payload (after its 8-byte header). */
static inline int os_hic_palette(const uint8_t *hic, size_t bytes, uint32_t offset, uint16_t out[256])
{
    if (!hic || bytes < 8 || offset > bytes - 8 || bytes - 8 - offset < 512) return 0;
    for (unsigned i = 0; i < 256; ++i) out[i] = os_read16(hic + 8 + offset + 2 * i);
    return 1;
}
#endif
