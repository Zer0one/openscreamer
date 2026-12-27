/* Glide shader math adapted from the POD native port, MIT;
 * see third_party/pod_glide/LICENSE. */
#ifdef VULKAN
layout(std430, set=0, binding=0) readonly buffer State { uint p[GS_PARAMETER_COUNT]; float f[GS_FLOAT_COUNT]; };
#else
uniform uint p[GS_PARAMETER_COUNT];
uniform float f[GS_FLOAT_COUNT];
#endif
#include "common/glide/glide_rgb565.inc"
#ifdef VULKAN
layout(set=0, binding=1) uniform sampler2D tex;
layout(input_attachment_index=0, set=0, binding=2) uniform subpassInput lastPixel;
#define LAST_PIXEL subpassLoad(lastPixel)
#else
uniform sampler2D tex;
uniform sampler2D lastPixel;
#define LAST_PIXEL texelFetch(lastPixel, ivec2(gl_FragCoord.xy), 0)
#endif
in vec4 iterated;
in vec3 uvq;
in vec2 depth;
out vec4 result;
vec4 unpack_color(uint c) { return vec4((c>>16u)&255u,(c>>8u)&255u,c&255u,c>>24u)/255.0; }
vec3 factor(uint k,vec4 l,vec4 o,vec4 t) {
    switch(k) {
    case 0u:return vec3(0);case 1u:return l.rgb;case 2u:return vec3(o.a);
    case 3u:return vec3(l.a);case 4u:return vec3(t.a);case 5u:return t.rgb;
    case 8u:return vec3(1);case 9u:return 1.0-l.rgb;case 10u:return vec3(1.0-o.a);
    case 11u:return vec3(1.0-l.a);case 12u:return vec3(1.0-t.a);default:return 1.0-t.rgb;
    }
}
float w_depth(float q) {
    if(q<0.0 || q>=1.0)return 0.0;
    if(q<=1.0/65536.0)return 1.0;
    uint exponent=(floatBitsToUint(q)>>23u)&255u;
    uint band=126u-exponent;
    uint significand=uint(floor(q*exp2(float(band)+1.0)*4096.0));
    return float(min(65535u,band*4096u+8192u-significand))/65535.0;
}
// SST-1 has four fractional bits per texture axis. Each interpolation
// stage truncates its RGBA8 result before the next stage uses it.
vec4 sst1_bilinear(vec2 uv, bool clamp_s, bool clamp_t) {
    ivec2 size = textureSize(tex, 0);
    vec2 st = vec2(clamp_s ? clamp(uv.x, 0.0, 1.0) : fract(uv.x),
                      clamp_t ? clamp(uv.y, 0.0, 1.0) : fract(uv.y)) * vec2(size) - 0.5;
    ivec2 lo = ivec2(floor(st)), hi = lo + 1;
    if (lo.x < 0) lo.x = clamp_s ? 0 : size.x - 1;
    if (lo.y < 0) lo.y = clamp_t ? 0 : size.y - 1;
    if (hi.x >= size.x) hi.x = clamp_s ? size.x - 1 : 0;
    if (hi.y >= size.y) hi.y = clamp_t ? size.y - 1 : 0;
    vec2 w = floor(fract(st) * 16.0) / 16.0;
    vec4 c00 = round(texelFetch(tex, ivec2(lo.x, lo.y), 0) * 255.0);
    vec4 c10 = round(texelFetch(tex, ivec2(hi.x, lo.y), 0) * 255.0);
    vec4 c01 = round(texelFetch(tex, ivec2(lo.x, hi.y), 0) * 255.0);
    vec4 c11 = round(texelFetch(tex, ivec2(hi.x, hi.y), 0) * 255.0);
    vec4 top = floor(mix(c00, c10, w.x)), bottom = floor(mix(c01, c11, w.x));
    return floor(mix(top, bottom, w.y)) / 255.0;
}
void main() {
    vec2 uv=abs(uvq.z)>1e-20?uvq.xy/uvq.z*vec2(f[4],f[5]):vec2(0);
    if (f[GS_SST1_WRITE] != 0.0 && p[GS_TEXTURE] != 0u)
        uv = uvq.xy * sst1_texture_reciprocal(uvq.z) * vec2(f[4],f[5]);
    vec4 t = vec4(1);
    if (p[GS_TEXTURE] != 0u) {
        if (p[GS_MIPMAP] == 0u && p[GS_MIN_FILTER] != 0u && p[GS_MAG_FILTER] != 0u)
            t = sst1_bilinear(uv, p[GS_CLAMP_S] != 0u, p[GS_CLAMP_T] != 0u);
        else
            t = p[GS_MIPMAP] != 0u ? texture(tex,uv) : textureLod(tex,uv,0.0);
    }
    if(p[GS_TEX_FUNC]==0u||p[GS_TEX_FUNC]==2u)t=vec4(0);else if(p[GS_TEX_FUNC]==10u)t=vec4(1);
    if(p[GS_TEX_INVERT]!=0u)t.rgb=1.0-t.rgb;if(p[GS_TEX_ALPHA_INVERT]!=0u)t.a=1.0-t.a;
    if(p[GS_KEY_MODE]==2u && t.a<0.5)discard;
    if(p[GS_KEY_MODE]==1u && all(lessThan(abs(t.rgb-unpack_color(p[GS_KEY_COLOR]).rgb),vec3(0.5/255.0))))discard;
    vec4 cc=vec4(f[0],f[1],f[2],f[3]);
    vec4 l=p[GS_COLOR_LOCAL]==0u?iterated:(p[GS_COLOR_LOCAL]==1u?cc:vec4(depth.x/65535.0));
    vec4 o=p[GS_COLOR_OTHER]==0u?iterated:(p[GS_COLOR_OTHER]==1u?t:cc);
    vec3 k=factor(p[GS_COLOR_FACTOR],l,o,t),rgb=vec3(0);
    switch(p[GS_COLOR_FUNC]) {
    case 0u:break;case 1u:rgb=l.rgb;break;case 2u:rgb=vec3(l.a);break;
    case 3u:rgb=k*o.rgb;break;case 4u:rgb=k*o.rgb+l.rgb;break;
    case 5u:rgb=k*o.rgb+l.a;break;case 6u:rgb=k*(o.rgb-l.rgb);break;
    case 7u:rgb=k*(o.rgb-l.rgb)+l.rgb;break;case 8u:rgb=k*(o.rgb-l.rgb)+l.a;break;
    case 9u:rgb=(1.0-k)*l.rgb;break;case 16u:rgb=(1.0-k)*l.a;break;
    }
    if(p[GS_COLOR_INVERT]!=0u)rgb=1.0-rgb;
    float a=p[GS_ALPHA_SOURCE]==0u?cc.a:(p[GS_ALPHA_SOURCE]==1u?iterated.a:(p[GS_ALPHA_SOURCE]==2u?t.a:t.a*iterated.a));
    if(p[GS_FOG_MODE]==1u)rgb=mix(rgb,unpack_color(p[GS_FOG_COLOR]).rgb,clamp(iterated.a,0.0,1.0));
    if(p[GS_FOG_MODE]==2u) {
        float z=1.0/max(depth.y,1e-20);
        rgb=mix(rgb,unpack_color(p[GS_FOG_COLOR]).rgb,clamp((z-f[6])/(f[7]-f[6]),0.0,1.0));
    }
    if(p[GS_FOG_MODE]==3u) {
        uint w=uint(round(w_depth(depth.y)*65535.0)),index=min(w>>10u,63u);
        float base=f[8u+index],next=f[8u+min(index+1u,63u)];
        float delta=clamp((next-base)*4.0,0.0,255.0);
        float blend=base+floor(delta*float((w>>2u)&255u)/1024.0);
        // SST-1 scales the signed channel difference with an arithmetic >> 8.
        vec3 incoming=floor(clamp(rgb,0.0,1.0)*255.0+0.5);
        vec3 target=round(unpack_color(p[GS_FOG_COLOR]).rgb*255.0);
        rgb=(incoming+floor((target-incoming)*(blend+1.0)/256.0))/255.0;
    }
    if (f[GS_SST1_WRITE] != 0.0) {
        uint src = p[GS_SRC_RGB], dst = p[GS_DST_RGB];
        int d = sst1_dither(int(gl_FragCoord.x)+int(f[GS_RASTER_X]), int(gl_FragCoord.y)+int(f[GS_RASTER_Y]));
        int alpha = int(floor(clamp(a, 0.0, 1.0) * 255.0 + 0.5));
        vec3 prior = vec3(0.0);
        if (src != 4u || dst != 0u) prior = LAST_PIXEL.rgb;
        rgb = vec3(sst1_write_channel(rgb.r, prior.r, alpha, src, dst, d, false),
                    sst1_write_channel(rgb.g, prior.g, alpha, src, dst, d, true),
                    sst1_write_channel(rgb.b, prior.b, alpha, src, dst, d, false)) / 255.0;
    }
    result=clamp(vec4(rgb,a),0.0,1.0);
    gl_FragDepth=p[GS_DEPTH_MODE]==2u?w_depth(depth.y):clamp(depth.x/65535.0,0.0,1.0);
}
